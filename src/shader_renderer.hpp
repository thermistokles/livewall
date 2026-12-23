// Renders a Shadertoy-style fragment shader over the whole drawable.
#pragma once

#include <string>

namespace livewall {

// The user's shader defines `void mainImage(out vec4 fragColor, in vec2 fragCoord)`
// and may use these uniforms:
//   uniform vec3  iResolution; // drawable size in pixels, z = 1.0
//   uniform float iTime;       // seconds since start
//   uniform vec4  iMouse;      // xy = pointer position in pixels, zw = 0
class ShaderRenderer {
  public:
    // Needs a current OpenGL 3.3 core context. Throws std::runtime_error with the
    // compiler log if the shader does not compile.
    explicit ShaderRenderer(const std::string &main_image_source);
    ~ShaderRenderer();

    ShaderRenderer(const ShaderRenderer &) = delete;
    ShaderRenderer &operator=(const ShaderRenderer &) = delete;

    void render(int width, int height, float time, float mouse_x, float mouse_y);

    // A shader used when none is given on the command line.
    static const char *default_shader();

  private:
    unsigned int program_ = 0;
    unsigned int vertex_array_ = 0;
    int u_resolution_ = -1;
    int u_time_ = -1;
    int u_mouse_ = -1;
};

} // namespace livewall
