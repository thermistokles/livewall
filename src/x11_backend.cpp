#include "x11_backend.hpp"

#include <GL/glx.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace livewall {

namespace {

// glXCreateContextAttribsARB and glXSwapIntervalEXT are extensions, looked up at runtime.
using CreateContextAttribsFn = GLXContext (*)(Display *, GLXFBConfig, GLXContext, Bool,
                                              const int *);
using SwapIntervalExtFn = void (*)(Display *, GLXDrawable, int);

constexpr int kGlxContextMajorVersionArb = 0x2091;
constexpr int kGlxContextMinorVersionArb = 0x2092;
constexpr int kGlxContextProfileMaskArb = 0x9126;
constexpr int kGlxContextCoreProfileBitArb = 0x00000001;

bool has_extension(const char *list, const char *name) {
    if (list == nullptr) {
        return false;
    }
    const std::size_t len = std::strlen(name);
    for (const char *p = list; (p = std::strstr(p, name)) != nullptr; p += len) {
        const bool starts = p == list || p[-1] == ' ';
        const bool ends = p[len] == ' ' || p[len] == '\0';
        if (starts && ends) {
            return true;
        }
    }
    return false;
}

struct DisplayDeleter {
    void operator()(Display *d) const { XCloseDisplay(d); }
};

// Other clients' windows can disappear at any moment, for example between reading
// the client list and asking for a window's state. Xlib's default handler exits the
// process on such errors, so this one ignores them and reports the rest.
int on_x_error(Display *display, XErrorEvent *error) {
    if (error->error_code == BadWindow || error->error_code == BadDrawable) {
        return 0;
    }
    char text[256];
    XGetErrorText(display, error->error_code, text, sizeof text);
    std::fprintf(stderr, "livewall: X error: %s (request %d)\n", text,
                 static_cast<int>(error->request_code));
    return 0;
}

// Reads a 32-bit window property (ATOM, CARDINAL or WINDOW). Xlib returns those as
// arrays of long. Empty if the property is missing or has another format.
std::vector<unsigned long> read_property32(Display *d, Window w, Atom property, Atom type) {
    Atom actual_type = None;
    int actual_format = 0;
    unsigned long count = 0;
    unsigned long bytes_after = 0;
    unsigned char *data = nullptr;
    const int status = XGetWindowProperty(d, w, property, 0, 1024, False, type, &actual_type,
                                          &actual_format, &count, &bytes_after, &data);
    std::vector<unsigned long> values;
    if (status == Success && data != nullptr && actual_type == type && actual_format == 32) {
        const auto *longs = reinterpret_cast<const unsigned long *>(data);
        values.assign(longs, longs + count);
    }
    if (data != nullptr) {
        XFree(data);
    }
    return values;
}

constexpr unsigned long kAllDesktops = 0xFFFFFFFF;

} // namespace

struct X11Backend::Impl {
    std::unique_ptr<Display, DisplayDeleter> display;
    int screen = 0;
    Window window = 0;
    Window root = 0;
    Colormap colormap = 0;
    int (*previous_error_handler)(Display *, XErrorEvent *) = nullptr;
    GLXContext context = nullptr;
    Atom wm_delete = 0;
    Size size;

    Atom atom(const char *name) const { return XInternAtom(display.get(), name, False); }

    void set_desktop_hints() {
        Display *d = display.get();

        Atom type = atom("_NET_WM_WINDOW_TYPE_DESKTOP");
        XChangeProperty(d, window, atom("_NET_WM_WINDOW_TYPE"), XA_ATOM, 32, PropModeReplace,
                        reinterpret_cast<unsigned char *>(&type), 1);

        Atom states[] = {atom("_NET_WM_STATE_BELOW"), atom("_NET_WM_STATE_STICKY"),
                         atom("_NET_WM_STATE_SKIP_TASKBAR"), atom("_NET_WM_STATE_SKIP_PAGER")};
        XChangeProperty(d, window, atom("_NET_WM_STATE"), XA_ATOM, 32, PropModeReplace,
                        reinterpret_cast<unsigned char *>(states), 4);

        // Show on every virtual desktop.
        long all_desktops = 0xFFFFFFFF;
        XChangeProperty(d, window, atom("_NET_WM_DESKTOP"), XA_CARDINAL, 32, PropModeReplace,
                        reinterpret_cast<unsigned char *>(&all_desktops), 1);
    }
};

X11Backend::X11Backend(const BackendOptions &options) : impl_(std::make_unique<Impl>()) {
    Impl &s = *impl_;
    s.display.reset(XOpenDisplay(nullptr));
    if (!s.display) {
        throw std::runtime_error("cannot open X display (is DISPLAY set?)");
    }
    Display *d = s.display.get();
    s.screen = DefaultScreen(d);
    s.previous_error_handler = XSetErrorHandler(on_x_error);

    const int fb_attribs[] = {GLX_X_RENDERABLE,
                              True,
                              GLX_DRAWABLE_TYPE,
                              GLX_WINDOW_BIT,
                              GLX_RENDER_TYPE,
                              GLX_RGBA_BIT,
                              GLX_X_VISUAL_TYPE,
                              GLX_TRUE_COLOR,
                              GLX_RED_SIZE,
                              8,
                              GLX_GREEN_SIZE,
                              8,
                              GLX_BLUE_SIZE,
                              8,
                              GLX_DOUBLEBUFFER,
                              True,
                              None};
    int count = 0;
    GLXFBConfig *configs = glXChooseFBConfig(d, s.screen, fb_attribs, &count);
    if (configs == nullptr || count == 0) {
        throw std::runtime_error("no suitable GLX framebuffer config");
    }
    GLXFBConfig config = configs[0];
    XFree(configs);

    XVisualInfo *visual = glXGetVisualFromFBConfig(d, config);
    if (visual == nullptr) {
        throw std::runtime_error("no X visual for GLX framebuffer config");
    }

    Window root = RootWindow(d, s.screen);
    s.root = root;
    if (options.windowed) {
        s.size = options.windowed_size;
    } else {
        s.size = {DisplayWidth(d, s.screen), DisplayHeight(d, s.screen)};
    }

    s.colormap = XCreateColormap(d, root, visual->visual, AllocNone);
    XSetWindowAttributes attrs{};
    attrs.colormap = s.colormap;
    attrs.background_pixel = BlackPixel(d, s.screen);
    attrs.border_pixel = 0;
    attrs.event_mask = StructureNotifyMask | ExposureMask | PointerMotionMask;
    s.window = XCreateWindow(d, root, 0, 0, static_cast<unsigned>(s.size.width),
                             static_cast<unsigned>(s.size.height), 0, visual->depth, InputOutput,
                             visual->visual, CWColormap | CWBackPixel | CWBorderPixel | CWEventMask,
                             &attrs);
    XFree(visual);

    XStoreName(d, s.window, "livewall");
    XClassHint class_hint{const_cast<char *>("livewall"), const_cast<char *>("livewall")};
    XSetClassHint(d, s.window, &class_hint);
    s.wm_delete = s.atom("WM_DELETE_WINDOW");
    XSetWMProtocols(d, s.window, &s.wm_delete, 1);
    if (!options.windowed) {
        s.set_desktop_hints();
    }

    const char *glx_extensions = glXQueryExtensionsString(d, s.screen);
    auto create_context = reinterpret_cast<CreateContextAttribsFn>(
        glXGetProcAddressARB(reinterpret_cast<const GLubyte *>("glXCreateContextAttribsARB")));
    if (!has_extension(glx_extensions, "GLX_ARB_create_context") || create_context == nullptr) {
        throw std::runtime_error("GLX_ARB_create_context is not supported");
    }
    const int context_attribs[] = {kGlxContextMajorVersionArb,
                                   3,
                                   kGlxContextMinorVersionArb,
                                   3,
                                   kGlxContextProfileMaskArb,
                                   kGlxContextCoreProfileBitArb,
                                   None};
    s.context = create_context(d, config, nullptr, True, context_attribs);
    XSync(d, False);
    if (s.context == nullptr) {
        throw std::runtime_error("cannot create an OpenGL 3.3 core context");
    }

    XMapWindow(d, s.window);
    if (!options.windowed) {
        XLowerWindow(d, s.window);
    }
    glXMakeCurrent(d, s.window, s.context);

    // Sync to vblank where the driver allows it, so we never render faster than the display.
    if (has_extension(glx_extensions, "GLX_EXT_swap_control")) {
        auto swap_interval = reinterpret_cast<SwapIntervalExtFn>(
            glXGetProcAddressARB(reinterpret_cast<const GLubyte *>("glXSwapIntervalEXT")));
        if (swap_interval != nullptr) {
            swap_interval(d, s.window, 1);
        }
    }
}

X11Backend::~X11Backend() {
    Impl &s = *impl_;
    Display *d = s.display.get();
    if (s.context != nullptr) {
        glXMakeCurrent(d, None, nullptr);
        glXDestroyContext(d, s.context);
    }
    if (s.window != 0) {
        XDestroyWindow(d, s.window);
    }
    if (s.colormap != 0) {
        XFreeColormap(d, s.colormap);
    }
    XSync(d, False);
    XSetErrorHandler(s.previous_error_handler);
}

bool X11Backend::process_events() {
    Impl &s = *impl_;
    Display *d = s.display.get();
    while (XPending(d) > 0) {
        XEvent event;
        XNextEvent(d, &event);
        switch (event.type) {
        case ConfigureNotify:
            s.size = {event.xconfigure.width, event.xconfigure.height};
            break;
        case ClientMessage:
            if (static_cast<Atom>(event.xclient.data.l[0]) == s.wm_delete) {
                return false;
            }
            break;
        default:
            break;
        }
    }
    return true;
}

Size X11Backend::size() const { return impl_->size; }

void X11Backend::pointer(float &x, float &y) const {
    Display *d = impl_->display.get();
    Window root_return = 0;
    Window child_return = 0;
    int root_x = 0;
    int root_y = 0;
    int win_x = 0;
    int win_y = 0;
    unsigned int mask = 0;
    // A desktop window sits under every other window, so it never gets motion events
    // while the cursor is over them. Query the pointer directly instead.
    XQueryPointer(d, impl_->window, &root_return, &child_return, &root_x, &root_y, &win_x, &win_y,
                  &mask);
    x = static_cast<float>(win_x);
    y = static_cast<float>(impl_->size.height - win_y);
}

void X11Backend::swap_buffers() { glXSwapBuffers(impl_->display.get(), impl_->window); }

void *X11Backend::gl_proc_address(const char *name) {
    return reinterpret_cast<void *>(glXGetProcAddressARB(reinterpret_cast<const GLubyte *>(name)));
}

Rect X11Backend::screen_rect() const {
    const Impl &s = *impl_;
    int x = 0;
    int y = 0;
    Window child = 0;
    XTranslateCoordinates(s.display.get(), s.window, s.root, 0, 0, &x, &y, &child);
    return {x, y, s.size.width, s.size.height};
}

Rect X11Backend::work_area() const {
    const Impl &s = *impl_;
    Display *d = s.display.get();
    const Rect screen = screen_rect();
    // _NET_WORKAREA holds x, y, width, height for each virtual desktop.
    const std::vector<unsigned long> areas =
        read_property32(d, s.root, s.atom("_NET_WORKAREA"), XA_CARDINAL);
    const std::vector<unsigned long> current =
        read_property32(d, s.root, s.atom("_NET_CURRENT_DESKTOP"), XA_CARDINAL);
    const std::size_t desktop = current.empty() ? 0 : current[0];
    if (areas.size() < (desktop + 1) * 4) {
        return screen;
    }
    const unsigned long *a = &areas[desktop * 4];
    const int x0 = std::max(screen.x, static_cast<int>(a[0]));
    const int y0 = std::max(screen.y, static_cast<int>(a[1]));
    const int x1 = std::min(screen.x + screen.width, static_cast<int>(a[0] + a[2]));
    const int y1 = std::min(screen.y + screen.height, static_cast<int>(a[1] + a[3]));
    if (x1 <= x0 || y1 <= y0) {
        return screen;
    }
    return {x0, y0, x1 - x0, y1 - y0};
}

std::vector<CoveringWindow> X11Backend::covering_windows() const {
    const Impl &s = *impl_;
    Display *d = s.display.get();
    const Atom net_wm_state = s.atom("_NET_WM_STATE");
    const Atom state_fullscreen = s.atom("_NET_WM_STATE_FULLSCREEN");
    const Atom state_max_horz = s.atom("_NET_WM_STATE_MAXIMIZED_HORZ");
    const Atom state_max_vert = s.atom("_NET_WM_STATE_MAXIMIZED_VERT");
    const Atom state_hidden = s.atom("_NET_WM_STATE_HIDDEN");
    const Atom net_wm_desktop = s.atom("_NET_WM_DESKTOP");
    const Atom net_frame_extents = s.atom("_NET_FRAME_EXTENTS");

    const std::vector<unsigned long> clients =
        read_property32(d, s.root, s.atom("_NET_CLIENT_LIST"), XA_WINDOW);
    const std::vector<unsigned long> current =
        read_property32(d, s.root, s.atom("_NET_CURRENT_DESKTOP"), XA_CARDINAL);

    std::vector<CoveringWindow> result;
    for (unsigned long id : clients) {
        const auto w = static_cast<Window>(id);
        if (w == s.window) {
            continue;
        }

        // Skip windows on other virtual desktops.
        const std::vector<unsigned long> desktop =
            read_property32(d, w, net_wm_desktop, XA_CARDINAL);
        if (!desktop.empty() && !current.empty() && desktop[0] != kAllDesktops &&
            desktop[0] != current[0]) {
            continue;
        }

        bool fullscreen = false;
        bool max_horz = false;
        bool max_vert = false;
        bool hidden = false;
        for (unsigned long atom : read_property32(d, w, net_wm_state, XA_ATOM)) {
            fullscreen |= atom == state_fullscreen;
            max_horz |= atom == state_max_horz;
            max_vert |= atom == state_max_vert;
            hidden |= atom == state_hidden; // Minimized.
        }
        if (hidden || !(fullscreen || (max_horz && max_vert))) {
            continue;
        }

        XWindowAttributes attrs{};
        if (XGetWindowAttributes(d, w, &attrs) == 0 || attrs.map_state != IsViewable) {
            continue;
        }
        // Client windows sit inside the window manager's frames, so attrs.x/y are
        // relative to the frame. Translate to root coordinates.
        int x = 0;
        int y = 0;
        Window child = 0;
        if (XTranslateCoordinates(d, w, s.root, 0, 0, &x, &y, &child) == 0) {
            continue;
        }
        Rect rect{x, y, attrs.width, attrs.height};
        // Add the title bar and borders the window manager draws around the client.
        const std::vector<unsigned long> frame =
            read_property32(d, w, net_frame_extents, XA_CARDINAL);
        if (frame.size() == 4) { // left, right, top, bottom
            const auto left = static_cast<int>(frame[0]);
            const auto top = static_cast<int>(frame[2]);
            rect = {rect.x - left, rect.y - top, rect.width + left + static_cast<int>(frame[1]),
                    rect.height + top + static_cast<int>(frame[3])};
        }
        result.push_back({rect, fullscreen ? WindowState::Fullscreen : WindowState::Maximized});
    }
    return result;
}

} // namespace livewall
