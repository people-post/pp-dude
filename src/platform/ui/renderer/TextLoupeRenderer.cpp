#include "TextLoupeRenderer.h"

#include <ui/render/GlBackend.h>
#include <ui/render/Renderer_GL3.h>

#if defined(UI_GL_ES3)
#define LOUPE_SHADER_HEADER PP_UI_SHADER_HEADER_GLES
#if defined(__APPLE__) && TARGET_OS_IPHONE
#include <OpenGLES/ES3/gl.h>
#else
#include <GLES3/gl3.h>
#endif
#else
#define LOUPE_SHADER_HEADER "#version 330 core\n"
#include "Include_GL3.h"
#endif

#include <ui/base/Log.h>
#include <ui/paint/RenderManager.h>

#include <algorithm>

#include "platform/ui/renderer/TextLoupeGeometry.h"

namespace {

using pp::dude::platform::LoupeCapture;
using pp::dude::platform::LoupeCaptureFor;
using pp::dude::platform::LoupeCentre;
using pp::dude::platform::LoupePoint;
using pp::dude::platform::LoupeShape;
using pp::dude::platform::LoupeShapePx;

constexpr float kLoupeEdgeSoftnessDp = 1.5f;
constexpr float kLoupeShadowSpreadDp = 4.f;
constexpr float kLoupeShadowBlurDp = 8.f;
constexpr float kLoupeShadowAlpha = 0.28f;

struct LoupeGpuState {
  bool initialized = false;
  GLuint capture_framebuffer = 0;
  GLuint capture_texture = 0;
  int capture_texture_width = 0;
  int capture_texture_height = 0;

  GLuint program = 0;
  GLuint shadow_program = 0;
  GLuint vao = 0;
  GLuint vbo = 0;
  GLint uniform_projection = -1;
  GLint uniform_center = -1;
  GLint uniform_half_size = -1;
  GLint uniform_corner_radius = -1;
  GLint uniform_capture_texture = -1;
  GLint uniform_edge_softness = -1;
  GLint uniform_shadow_projection = -1;
  GLint uniform_shadow_center = -1;
  GLint uniform_shadow_half_size = -1;
  GLint uniform_shadow_corner_radius = -1;
  GLint uniform_shadow_blur = -1;
  GLint uniform_shadow_color = -1;
};

LoupeGpuState g_state;

const char* kVertexShader = LOUPE_SHADER_HEADER R"(
layout(location = 0) in vec2 in_position;
uniform mat4 u_projection;
out vec2 v_screen_pos;
void main() {
	v_screen_pos = in_position;
	gl_Position = u_projection * vec4(in_position, 0.0, 1.0);
}
)";

// Signed distance to a rounded box (negative inside). With the corner radius at half the height, it is a capsule.
#define LOUPE_ROUNDED_BOX_SDF                                     \
  "float RoundedBoxDistance(vec2 p, vec2 half_size, float r) {\n" \
  "	vec2 q = abs(p) - (half_size - vec2(r));\n"                   \
  "	return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;\n"  \
  "}\n"

// The capture holds the loupe's size over the zoom, so its edges map to the loupe's edges.
const char* kLoupeFragmentShader = LOUPE_SHADER_HEADER LOUPE_ROUNDED_BOX_SDF R"(
uniform vec2 u_center;
uniform vec2 u_half_size;
uniform float u_corner_radius;
uniform sampler2D u_capture_texture;
uniform float u_edge_softness;
in vec2 v_screen_pos;
out vec4 frag_color;

void main() {
	vec2 delta = v_screen_pos - u_center;
	float dist = RoundedBoxDistance(delta, u_half_size, u_corner_radius);
	float alpha = 1.0 - smoothstep(-u_edge_softness, 0.0, dist);
	if (alpha <= 0.0)
		discard;

	vec2 uv = vec2(0.5 + 0.5 * delta.x / u_half_size.x, 0.5 - 0.5 * delta.y / u_half_size.y);
	vec3 color = texture(u_capture_texture, uv).rgb;

	float rim = smoothstep(-2.0, -1.0, dist) * (1.0 - smoothstep(-1.0, 0.0, dist));
	color = mix(color, vec3(1.0), rim);

	frag_color = vec4(color, alpha);
}
)";

const char* kShadowFragmentShader = LOUPE_SHADER_HEADER LOUPE_ROUNDED_BOX_SDF R"(
uniform vec2 u_center;
uniform vec2 u_half_size;
uniform float u_corner_radius;
uniform float u_blur;
uniform vec4 u_color;
in vec2 v_screen_pos;
out vec4 frag_color;

void main() {
	float dist = RoundedBoxDistance(v_screen_pos - u_center, u_half_size, u_corner_radius);
	float alpha = u_color.a * (1.0 - smoothstep(-u_blur, 0.0, dist));
	if (alpha <= 0.0)
		discard;
	frag_color = vec4(u_color.rgb, alpha);
}
)";

GLuint CompileShader(GLenum type, const char* source) {
  GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &source, nullptr);
  glCompileShader(shader);
  return shader;
}

GLuint LinkProgram(GLuint vertex_shader, GLuint fragment_shader) {
  GLuint program = glCreateProgram();
  glAttachShader(program, vertex_shader);
  glAttachShader(program, fragment_shader);
  glLinkProgram(program);
  glDeleteShader(vertex_shader);
  glDeleteShader(fragment_shader);
  return program;
}

void EnsureCaptureTarget(int texture_width, int texture_height) {
  texture_width = std::max(texture_width, 1);
  texture_height = std::max(texture_height, 1);
  if (g_state.initialized && g_state.capture_texture_width == texture_width &&
      g_state.capture_texture_height == texture_height)
    return;

  if (g_state.capture_framebuffer) {
    glDeleteFramebuffers(1, &g_state.capture_framebuffer);
    g_state.capture_framebuffer = 0;
  }
  if (g_state.capture_texture) {
    glDeleteTextures(1, &g_state.capture_texture);
    g_state.capture_texture = 0;
  }

  glGenTextures(1, &g_state.capture_texture);
  glBindTexture(GL_TEXTURE_2D, g_state.capture_texture);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, texture_width, texture_height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  glGenFramebuffers(1, &g_state.capture_framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, g_state.capture_framebuffer);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_state.capture_texture, 0);
#if defined(UI_PLATFORM_EMSCRIPTEN) || defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
  {
    const GLenum draw_buffer = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &draw_buffer);
  }
#endif
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    ui::Log::Message(ui::Log::LT_ERROR, "TextLoupe capture framebuffer is incomplete.");
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glBindTexture(GL_TEXTURE_2D, 0);

  g_state.capture_texture_width = texture_width;
  g_state.capture_texture_height = texture_height;
}

void EnsurePrograms() {
  if (g_state.program != 0)
    return;

  const GLuint vertex_shader = CompileShader(GL_VERTEX_SHADER, kVertexShader);
  g_state.program = LinkProgram(vertex_shader, CompileShader(GL_FRAGMENT_SHADER, kLoupeFragmentShader));
  g_state.shadow_program = LinkProgram(CompileShader(GL_VERTEX_SHADER, kVertexShader),
                                       CompileShader(GL_FRAGMENT_SHADER, kShadowFragmentShader));

  g_state.uniform_projection = glGetUniformLocation(g_state.program, "u_projection");
  g_state.uniform_center = glGetUniformLocation(g_state.program, "u_center");
  g_state.uniform_half_size = glGetUniformLocation(g_state.program, "u_half_size");
  g_state.uniform_corner_radius = glGetUniformLocation(g_state.program, "u_corner_radius");
  g_state.uniform_capture_texture = glGetUniformLocation(g_state.program, "u_capture_texture");
  g_state.uniform_edge_softness = glGetUniformLocation(g_state.program, "u_edge_softness");

  g_state.uniform_shadow_projection = glGetUniformLocation(g_state.shadow_program, "u_projection");
  g_state.uniform_shadow_center = glGetUniformLocation(g_state.shadow_program, "u_center");
  g_state.uniform_shadow_half_size = glGetUniformLocation(g_state.shadow_program, "u_half_size");
  g_state.uniform_shadow_corner_radius = glGetUniformLocation(g_state.shadow_program, "u_corner_radius");
  g_state.uniform_shadow_blur = glGetUniformLocation(g_state.shadow_program, "u_blur");
  g_state.uniform_shadow_color = glGetUniformLocation(g_state.shadow_program, "u_color");

  glGenVertexArrays(1, &g_state.vao);
  glGenBuffers(1, &g_state.vbo);
  glBindVertexArray(g_state.vao);
  glBindBuffer(GL_ARRAY_BUFFER, g_state.vbo);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 2, nullptr);
  glBindVertexArray(0);

  g_state.initialized = true;
}

// Two triangles over the box; the fragment shader cuts the capsule out of it.
void DrawBox(LoupePoint center, float half_width, float half_height) {
  const float x0 = center.x - half_width;
  const float x1 = center.x + half_width;
  const float y0 = center.y - half_height;
  const float y1 = center.y + half_height;
  const float vertices[12] = {x0, y0, x1, y0, x1, y1, x0, y0, x1, y1, x0, y1};
  glBindVertexArray(g_state.vao);
  glBindBuffer(GL_ARRAY_BUFFER, g_state.vbo);
  glBufferData(GL_ARRAY_BUFFER, GLsizei(sizeof(vertices)), vertices, GL_STREAM_DRAW);
  glDrawArrays(GL_TRIANGLES, 0, 6);
  glBindVertexArray(0);
}

} // namespace

namespace TextLoupeRenderer {

void ReleaseGpuResources() {
  // After EGL context loss, GL names are invalid; drop state without glDelete*.
  g_state = {};
}

void Render(ui::TextLoupePhase phase, const ui::TextLoupeState& state, RenderInterface_GL3& renderer, float dp_ratio) {
  if (!state.active)
    return;

  EnsurePrograms();

  const int viewport_width = renderer.GetViewportWidth();
  const int viewport_height = renderer.GetViewportHeight();
  const LoupePoint anchor{state.anchor.x, state.anchor.y};
  const LoupeCapture capture = LoupeCaptureFor(anchor, dp_ratio, viewport_width, viewport_height);
  ui::Rectanglei capture_region;
  capture_region.p0.x = capture.region.x0;
  capture_region.p0.y = capture.region.y0;
  capture_region.p1.x = capture.region.x1;
  capture_region.p1.y = capture.region.y1;
  if (!capture_region.Valid())
    return;

  EnsureCaptureTarget(capture.width, capture.height);

  if (phase == ui::TextLoupePhase::Capture) {
    renderer.BlitTopLayerRegion(capture_region, g_state.capture_framebuffer, capture.width, capture.height);
    return;
  }

  renderer.BindTopLayerFramebuffer();

  glDisable(GL_SCISSOR_TEST);
  glEnable(GL_BLEND);
  glBlendEquation(GL_FUNC_ADD);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

  const float projection[16] = {
      2.f / float(viewport_width),
      0.f,
      0.f,
      0.f,
      0.f,
      -2.f / float(viewport_height),
      0.f,
      0.f,
      0.f,
      0.f,
      -1.f,
      0.f,
      -1.f,
      1.f,
      0.f,
      1.f,
  };

  const LoupeShape shape = LoupeShapePx(dp_ratio);
  const LoupePoint center = LoupeCentre(anchor, dp_ratio, viewport_width, viewport_height);

  const float spread = kLoupeShadowSpreadDp * dp_ratio;
  glUseProgram(g_state.shadow_program);
  glUniformMatrix4fv(g_state.uniform_shadow_projection, 1, GL_FALSE, projection);
  glUniform2f(g_state.uniform_shadow_center, center.x, center.y);
  glUniform2f(g_state.uniform_shadow_half_size, shape.half_width_px + spread, shape.half_height_px + spread);
  glUniform1f(g_state.uniform_shadow_corner_radius, shape.corner_radius_px + spread);
  glUniform1f(g_state.uniform_shadow_blur, kLoupeShadowBlurDp * dp_ratio);
  glUniform4f(g_state.uniform_shadow_color, 0.f, 0.f, 0.f, kLoupeShadowAlpha);
  DrawBox(center, shape.half_width_px + spread, shape.half_height_px + spread);

  glUseProgram(g_state.program);
  glUniformMatrix4fv(g_state.uniform_projection, 1, GL_FALSE, projection);
  glUniform2f(g_state.uniform_center, center.x, center.y);
  glUniform2f(g_state.uniform_half_size, shape.half_width_px, shape.half_height_px);
  glUniform1f(g_state.uniform_corner_radius, shape.corner_radius_px);
  glUniform1f(g_state.uniform_edge_softness, kLoupeEdgeSoftnessDp * dp_ratio);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, g_state.capture_texture);
  glUniform1i(g_state.uniform_capture_texture, 0);
  DrawBox(center, shape.half_width_px, shape.half_height_px);
  glBindTexture(GL_TEXTURE_2D, 0);
}

} // namespace TextLoupeRenderer
