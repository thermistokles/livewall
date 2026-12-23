#include "shader_renderer.hpp"

// libGL on Linux exports the OpenGL 3.3 entry points directly, so no loader is needed yet.
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>

#include <stdexcept>
#include <string>

namespace livewall {

namespace {

// A single triangle that covers the screen, generated from gl_VertexID.
constexpr const char *kVertexSource = R"(#version 330 core
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

constexpr const char *kFragmentPrefix = R"(#version 330 core
uniform vec3 iResolution;
uniform float iTime;
uniform vec4 iMouse;
out vec4 livewall_FragColor;
#line 1
)";

constexpr const char *kFragmentSuffix = R"(
void main() {
    mainImage(livewall_FragColor, gl_FragCoord.xy);
}
)";

constexpr const char *kDefaultShader = R"(// Aurora Drift: soft bands of colour that slowly move.
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    float t = iTime * 0.15;
    float band = sin(uv.x * 3.0 + t * 2.0 + sin(uv.y * 4.0 - t) * 1.5);
    float glow = smoothstep(0.2, 0.0, abs(uv.y - 0.55 - 0.15 * band));
    vec3 sky = mix(vec3(0.02, 0.03, 0.08), vec3(0.05, 0.02, 0.12), uv.y);
    vec3 aurora = mix(vec3(0.05, 0.65, 0.64), vec3(0.49, 0.23, 0.93), uv.x + 0.3 * band);
    fragColor = vec4(sky + aurora * glow * 0.8, 1.0);
}
)";

std::string info_log(GLuint object, bool is_program) {
    GLint length = 0;
    if (is_program) {
        glGetProgramiv(object, GL_INFO_LOG_LENGTH, &length);
    } else {
        glGetShaderiv(object, GL_INFO_LOG_LENGTH, &length);
    }
    std::string log(static_cast<std::size_t>(length > 0 ? length : 1), '\0');
    if (is_program) {
        glGetProgramInfoLog(object, length, nullptr, log.data());
    } else {
        glGetShaderInfoLog(object, length, nullptr, log.data());
    }
    return log;
}

GLuint compile(GLenum type, const std::string &source) {
    GLuint shader = glCreateShader(type);
    const char *text = source.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        std::string log = info_log(shader, false);
        glDeleteShader(shader);
        throw std::runtime_error("shader compile error:\n" + log);
    }
    return shader;
}

} // namespace

ShaderRenderer::ShaderRenderer(const std::string &main_image_source) {
    GLuint vertex = compile(GL_VERTEX_SHADER, kVertexSource);
    GLuint fragment = 0;
    try {
        fragment = compile(GL_FRAGMENT_SHADER,
                           std::string(kFragmentPrefix) + main_image_source + kFragmentSuffix);
    } catch (...) {
        glDeleteShader(vertex);
        throw;
    }

    program_ = glCreateProgram();
    glAttachShader(program_, vertex);
    glAttachShader(program_, fragment);
    glLinkProgram(program_);
    glDeleteShader(vertex);
    glDeleteShader(fragment);

    GLint ok = GL_FALSE;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        std::string log = info_log(program_, true);
        glDeleteProgram(program_);
        throw std::runtime_error("shader link error:\n" + log);
    }

    u_resolution_ = glGetUniformLocation(program_, "iResolution");
    u_time_ = glGetUniformLocation(program_, "iTime");
    u_mouse_ = glGetUniformLocation(program_, "iMouse");

    // The core profile needs a vertex array bound to draw, even with no attributes.
    glGenVertexArrays(1, &vertex_array_);
}

ShaderRenderer::~ShaderRenderer() {
    glDeleteVertexArrays(1, &vertex_array_);
    glDeleteProgram(program_);
}

void ShaderRenderer::render(int width, int height, float time, float mouse_x, float mouse_y) {
    glViewport(0, 0, width, height);
    glUseProgram(program_);
    glUniform3f(u_resolution_, static_cast<float>(width), static_cast<float>(height), 1.0f);
    glUniform1f(u_time_, time);
    glUniform4f(u_mouse_, mouse_x, mouse_y, 0.0f, 0.0f);
    glBindVertexArray(vertex_array_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

const char *ShaderRenderer::default_shader() { return kDefaultShader; }

} // namespace livewall
