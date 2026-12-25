#include "OpenGL.h"
#include "Compose.h"
#include <epoxy/gl.h>
#include <stdexcept>

namespace gui {
namespace {
constexpr char vertex[] = R"(#version 330 core
uniform vec4 bounds;
const vec2 corners[6]=vec2[](vec2(0,0),vec2(1,0),vec2(0,1),vec2(0,1),vec2(1,0),vec2(1,1));
void main(){gl_Position=vec4(bounds.xy+corners[gl_VertexID]*bounds.zw,0,1);}
)";
constexpr char fragment[] =
#include "effects.gl.inc"
    ;
GLint get(GLenum key) {
    GLint value;
    glGetIntegerv(key, &value);
    return value;
}
// Only touch the application's current context. Restore bindings and raster state
// so an engine with its own GL state cache can resume on the next frame.
struct Pixels {
    GLenum buffer, alignment, row, rows, pixels;
    GLint oldBuffer, oldAlignment, oldRow, oldRows, oldPixels;
    explicit Pixels(bool pack = false)
        : buffer(pack ? GL_PIXEL_PACK_BUFFER : GL_PIXEL_UNPACK_BUFFER),
          alignment(pack ? GL_PACK_ALIGNMENT : GL_UNPACK_ALIGNMENT),
          row(pack ? GL_PACK_ROW_LENGTH : GL_UNPACK_ROW_LENGTH),
          rows(pack ? GL_PACK_SKIP_ROWS : GL_UNPACK_SKIP_ROWS),
          pixels(pack ? GL_PACK_SKIP_PIXELS : GL_UNPACK_SKIP_PIXELS),
          oldBuffer(get(pack ? GL_PIXEL_PACK_BUFFER_BINDING : GL_PIXEL_UNPACK_BUFFER_BINDING)),
          oldAlignment(get(alignment)), oldRow(get(row)), oldRows(get(rows)),
          oldPixels(get(pixels)) {
        glBindBuffer(buffer, 0);
        glPixelStorei(alignment, 4);
        glPixelStorei(row, 0);
        glPixelStorei(rows, 0);
        glPixelStorei(pixels, 0);
    }
    ~Pixels() {
        glBindBuffer(buffer, oldBuffer);
        glPixelStorei(alignment, oldAlignment);
        glPixelStorei(row, oldRow);
        glPixelStorei(rows, oldRows);
        glPixelStorei(pixels, oldPixels);
    }
};
struct DrawState {
    Pixels pixels;
    GLint active = get(GL_ACTIVE_TEXTURE), texture, sampler, program = get(GL_CURRENT_PROGRAM),
          vao = get(GL_VERTEX_ARRAY_BINDING), ubo = get(GL_UNIFORM_BUFFER_BINDING), base,
          read = get(GL_READ_FRAMEBUFFER_BINDING), draw = get(GL_DRAW_FRAMEBUFFER_BINDING),
          src = get(GL_BLEND_SRC_RGB), dst = get(GL_BLEND_DST_RGB), srcA = get(GL_BLEND_SRC_ALPHA),
          dstA = get(GL_BLEND_DST_ALPHA), eq = get(GL_BLEND_EQUATION_RGB),
          eqA = get(GL_BLEND_EQUATION_ALPHA);
    GLint viewport[4], poly[2];
    GLint64 offset, size;
    GLboolean mask[4];
    static constexpr GLenum caps[] = {
        GL_BLEND,        GL_DEPTH_TEST,       GL_CULL_FACE,          GL_SCISSOR_TEST,
        GL_STENCIL_TEST, GL_FRAMEBUFFER_SRGB, GL_RASTERIZER_DISCARD, GL_COLOR_LOGIC_OP};
    GLboolean enabled[std::size(caps)];
    DrawState() {
        glActiveTexture(GL_TEXTURE0);
        texture = get(GL_TEXTURE_BINDING_2D);
        sampler = get(GL_SAMPLER_BINDING);
        glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, 0, &base);
        glGetInteger64i_v(GL_UNIFORM_BUFFER_START, 0, &offset);
        glGetInteger64i_v(GL_UNIFORM_BUFFER_SIZE, 0, &size);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetIntegerv(GL_POLYGON_MODE, poly);
        glGetBooleanv(GL_COLOR_WRITEMASK, mask);
        for (size_t i = 0; i < std::size(caps); ++i) {
            enabled[i] = glIsEnabled(caps[i]);
            glDisable(caps[i]);
        }
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glColorMask(true, true, true, true);
    }
    ~DrawState() {
        glColorMask(mask[0], mask[1], mask[2], mask[3]);
        glPolygonMode(GL_FRONT_AND_BACK, poly[0]);
        glBlendEquationSeparate(eq, eqA);
        glBlendFuncSeparate(src, dst, srcA, dstA);
        for (size_t i = 0; i < std::size(caps); ++i)
            if (enabled[i])
                glEnable(caps[i]);
            else
                glDisable(caps[i]);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
        glBindVertexArray(vao);
        glUseProgram(program);
        if (base && size > 0)
            glBindBufferRange(GL_UNIFORM_BUFFER, 0, base, offset, size);
        else
            glBindBufferBase(GL_UNIFORM_BUFFER, 0, base);
        glBindBuffer(GL_UNIFORM_BUFFER, ubo);
        glBindSampler(0, sampler);
        glBindTexture(GL_TEXTURE_2D, texture);
        glActiveTexture(active);
    }
};
void attach(GLuint program, GLenum stage, const char* source) {
    auto shader = glCreateShader(stage);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048]{};
        glGetShaderInfoLog(shader, sizeof log, nullptr, log);
        glDeleteShader(shader);
        throw std::runtime_error(log);
    }
    glAttachShader(program, shader);
    glDeleteShader(shader);
}
} // namespace
OpenGLSurface::OpenGLSurface() = default;
OpenGLSurface::~OpenGLSurface() = default;
OpenGLSurface::State::State() {
    if (!epoxy_is_desktop_gl() || epoxy_gl_version() < 33)
        throw std::runtime_error("OpenGLSurface requires current desktop GL 3.3");
    program = glCreateProgram();
    try {
        attach(program, GL_VERTEX_SHADER, vertex);
        attach(program, GL_FRAGMENT_SHADER, fragment);
        glLinkProgram(program);
        GLint ok;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok)
            throw std::runtime_error("Failed to link GUI shaders");
    } catch (...) {
        glDeleteProgram(program);
        throw;
    }
    bounds = glGetUniformLocation(program, "bounds");
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &ubo);
    glGenFramebuffers(1, &fbo);
    glGenSamplers(1, &sampler);
    glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
OpenGLSurface::State::~State() {
    glDeleteProgram(program);
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &ubo);
    glDeleteFramebuffers(1, &fbo);
    glDeleteSamplers(1, &sampler);
}
OpenGLSurface::State::Texture::~Texture() {
    if (name)
        glDeleteTextures(1, &name);
}
void OpenGLSurface::State::Texture::resize(Uint32 width, Uint32 height) {
    if (width == w && height == h)
        return;
    auto old = get(GL_TEXTURE_BINDING_2D);
    Pixels pixels;
    if (!name)
        glGenTextures(1, &name);
    glBindTexture(GL_TEXTURE_2D, name);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindTexture(GL_TEXTURE_2D, old);
    w = width;
    h = height;
}
Uint32 OpenGLSurface::State::viewport(const std::string& id, Uint32 w, Uint32 h) {
    auto& texture = viewports[id];
    texture.resize(w, h);
    texture.used = true;
    return texture.name;
}
void uploadGL(const Framebuffer& frame, const std::function<void(std::span<std::byte>)>& write) {
    thread_local std::vector<std::byte> data;
    data.resize(size_t(frame.width) * frame.height * 4);
    write(data);
    Pixels pixels;
    auto old = get(GL_TEXTURE_BINDING_2D);
    glBindTexture(GL_TEXTURE_2D, frame.glTexture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.width, frame.height, GL_RGBA, GL_UNSIGNED_BYTE,
                    data.data());
    glBindTexture(GL_TEXTURE_2D, old);
}
void OpenGLSurface::State::present(const Effects& frame, cairo_surface_t* text) {
    DrawState restore;
    const int w = cairo_image_surface_get_width(text), h = cairo_image_surface_get_height(text);
    for (auto* t : {&target, &scratch, &overlay})
        t->resize(w, h);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, w, h);
    glUseProgram(program);
    glBindVertexArray(vao);
    glBindSampler(0, sampler);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    auto begin = [&](GLuint texture, bool clear) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        if (clear) {
            constexpr float transparent[4] = {};
            glClearBufferfv(GL_COLOR, 0, transparent);
        }
    };
    auto draw = [&](detail::Params p, GLuint source, float dx = 0, float dy = 0) {
        p.w = w;
        p.h = h;
        auto b = p.rect;
        glUniform4f(bounds, 2 * (b.x - dx) / w - 1, 2 * (b.y - dy) / h - 1,
                    2 * (b.width + 2 * dx) / w, 2 * (b.height + 2 * dy) / h);
        glBindTexture(GL_TEXTURE_2D, source);
        glBufferData(GL_UNIFORM_BUFFER, sizeof p, &p, GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    };
    auto upload = [&](const void* data, Rect r) {
        glBindTexture(GL_TEXTURE_2D, overlay.name);
        glTexSubImage2D(GL_TEXTURE_2D, 0, r.x, r.y, r.width, r.height, GL_BGRA, GL_UNSIGNED_BYTE,
                        data);
    };
    detail::compose(
        frame, text, target.name, scratch.name, overlay.name, upload, begin, [] {}, draw,
        [](const EffectCommand& c) { return c.glTexture; });
    // The compositor stores row zero at the bottom so Cairo uploads need no flip.
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, w, h, 0, h, w, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    std::erase_if(viewports, [](auto& entry) { return !entry.second.used; });
    for (auto& [id, texture] : viewports)
        texture.used = false;
}
void OpenGLSurface::State::capture(cairo_surface_t* surface) {
    Pixels pixels(true);
    auto old = get(GL_READ_FRAMEBUFFER_BINDING);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    cairo_surface_flush(surface);
    glReadPixels(0, 0, target.w, target.h, GL_BGRA, GL_UNSIGNED_BYTE,
                 cairo_image_surface_get_data(surface));
    cairo_surface_mark_dirty(surface);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, old);
}
} // namespace gui
