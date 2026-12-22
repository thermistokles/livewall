#include "x11_backend.hpp"

#include <GL/glx.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <cstring>
#include <stdexcept>
#include <string>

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

} // namespace

struct X11Backend::Impl {
    std::unique_ptr<Display, DisplayDeleter> display;
    int screen = 0;
    Window window = 0;
    Colormap colormap = 0;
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

} // namespace livewall
