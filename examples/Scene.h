#pragma once
#include <gui/gui.hpp>
#include <SDL3/SDL.h>
#ifdef WITH_OPENGL
#include <epoxy/gl.h>
#endif

#ifdef WITH_BGFX
#include <bgfx/bgfx.h>
#if BGFX_API_VERSION < 178
#undef WITH_BGFX
#endif
#endif
#ifdef WITH_BGFX
// Engine-side BGFX integration. The GUI sees only the shared RGBA8 surface.
class BgfxPass {
    bgfx::FrameBufferHandle fb = BGFX_INVALID_HANDLE;
    GLuint name{};
    Uint32 w{}, h{};

  public:
    explicit BgfxPass(SDL_GLContext context) {
        bgfx::renderFrame(); // single threaded, same command stream
        bgfx::Init init;
        init.type = bgfx::RendererType::OpenGL;
        init.fallback = false;
        init.platformData.context = context;
        init.swapChain.width = 32;
        init.swapChain.height = 32;
        if (!bgfx::init(init))
            throw std::runtime_error("BGFX GL initialization failed");
    }
    ~BgfxPass() {
        if (bgfx::isValid(fb))
            bgfx::destroy(fb);
        bgfx::shutdown();
    }
    void draw(GLuint texture, Uint32 width, Uint32 height, float angle) {
        if (texture != name || w != width || h != height) {
            if (bgfx::isValid(fb)) {
                bgfx::destroy(fb);
                fb = BGFX_INVALID_HANDLE;
            }
            name = texture;
            w = width;
            h = height;
            auto external = bgfx::createTexture2D(w, h, false, 1, bgfx::TextureFormat::RGBA8,
                                                  BGFX_TEXTURE_RT, nullptr, name);
            if (!bgfx::isValid(external))
                throw std::runtime_error("BGFX texture import failed");
            fb = bgfx::createFrameBuffer(1, &external, true);
            if (!bgfx::isValid(fb)) {
                bgfx::destroy(external);
                throw std::runtime_error("BGFX framebuffer creation failed");
            }
        }
        // Draw a three-channel meter into the corner of the scene.
        for (int i = 0; i < 3; ++i) {
            constexpr Uint32 colors[] = {0xfa727aff, 0x51e1aeff, 0x639bffff};
            bgfx::setViewFrameBuffer(i, fb);
            bgfx::setViewRect(i, 16, 16 + i * 10, Uint16(58 + 28 * SDL_sinf(angle * 3 + i)), 6);
            bgfx::setViewClear(i, BGFX_CLEAR_COLOR, colors[i]);
            bgfx::touch(i);
        }
        bgfx::frame();
    }
};
#endif
// Context creation, activation and presentation belong to Studio.

class Scene {
#ifdef WITH_OPENGL
    std::unique_ptr<gui::Window> offscreen;
    SDL_Window* contextWindow{};
    struct Context {
        SDL_GLContext handle{};
        ~Context() {
            if (handle)
                SDL_GL_DestroyContext(handle);
        }
    } context;
#ifdef WITH_BGFX
    std::unique_ptr<BgfxPass> meter;
#endif
    GLuint attached{};
    bool forceCopy{};
    GLuint program{}, vao{}, fbo{}, color{};
    Uint32 width{}, height{};
    void shader(GLenum stage, const char* code) {
        GLuint shader = glCreateShader(stage);
        glShaderSource(shader, 1, &code, nullptr);
        glCompileShader(shader);
        GLint ok;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024];
            glGetShaderInfoLog(shader, sizeof log, nullptr, log);
            throw std::runtime_error(log);
        }
        glAttachShader(program, shader);
        glDeleteShader(shader);
    }

  public:
    Scene(SDL_Window* window, bool bgfx, bool copy) : forceCopy(copy) {
        if (!window)
            offscreen = std::make_unique<gui::Window>("Offscreen", 32, 32,
                                                      SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        contextWindow = window ? window : offscreen->nativeHandle();
        context.handle = SDL_GL_CreateContext(contextWindow);
        if (!context.handle)
            throw std::runtime_error(SDL_GetError());
        SDL_GL_SetSwapInterval(0);
#ifdef WITH_BGFX
        if (bgfx)
            meter = std::make_unique<BgfxPass>(context.handle);
#endif
        glGenFramebuffers(1, &fbo);
        glGenTextures(1, &color);
        glGenVertexArrays(1, &vao);
        program = glCreateProgram();
        shader(GL_VERTEX_SHADER, R"(#version 330 core
            void main(){
                vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
                gl_Position=vec4(p*2.-1.,0,1);
            })");
        shader(GL_FRAGMENT_SHADER, R"(#version 330 core
            uniform vec2 size;
            uniform float angle;
            out vec4 pixel;
            float cube(vec3 p) {
                vec3 q=abs(p)-vec3(.68);
                return length(max(q,0.))+min(max(q.x,max(q.y,q.z)),0.)-.07;
            }
            void main(){
                vec2 uv=(gl_FragCoord.xy-.5*size)/min(size.x,size.y);
                vec3 ro=vec3(0.,1.65,4.1);
                vec3 forward=normalize(-ro);
                vec3 rd=normalize(forward+uv.x*vec3(1,0,0)+uv.y*cross(vec3(1,0,0),forward));
                float cs=cos(angle),sn=sin(angle);
                mat2 spin=mat2(cs,sn,-sn,cs);
                ro.xz=spin*ro.xz;rd.xz=spin*rd.xz;
                vec3 c=mix(vec3(.145,.18,.25),vec3(.055,.07,.11),uv.y+.5);
                if(rd.y<-.01){
                    vec2 floorPos=(ro+rd*(-.75-ro.y)/rd.y).xz;
                    vec2 g=abs(fract(floorPos+.5)-.5)/max(fwidth(floorPos),vec2(.001));
                    float fade=exp(-.07*dot(floorPos,floorPos));
                    c+=vec3(.19,.23,.32)*(1.-min(min(g.x,g.y),1.))*fade;
                    c*=1.-.7*exp(-dot(floorPos,floorPos)*.7);
                }
                float t=0.;
                for(int i=0;i<48;i++){
                    vec3 p=ro+rd*t;
                    float d=cube(p);
                    if(d<.0005){
                        vec2 e=vec2(.001,0);
                        vec3 n=normalize(vec3(cube(p+e.xyy)-cube(p-e.xyy),
                          cube(p+e.yxy)-cube(p-e.yxy),cube(p+e.yyx)-cube(p-e.yyx)));
                        vec3 l=normalize(vec3(-.45,.85,.4));
                        c=vec3(.33,.52,.98)*(.48+.7*max(dot(l,n),0.));
                        c+=.28*pow(1.-abs(dot(rd,n)),3.);
                        break;
                    }
                    t+=d;
                    if(t>10.)break;
                }
                pixel=vec4(c,1.);
            })");
        glLinkProgram(program);
        GLint ok;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok)
            throw std::runtime_error("Cannot link OpenGL scene");
    }
    ~Scene() {
        SDL_GL_MakeCurrent(contextWindow, context.handle);
#ifdef WITH_BGFX
        meter.reset();
#endif
        glDeleteTextures(1, &color);
        glDeleteFramebuffers(1, &fbo);
        glDeleteVertexArrays(1, &vao);
        glDeleteProgram(program);
    }
    void present() {
        if (!offscreen && !SDL_GL_SwapWindow(contextWindow))
            throw std::runtime_error(SDL_GetError());
    }
    void render(const gui::Framebuffer& target, float angle) {
        GLuint output = target.glTexture && !forceCopy ? target.glTexture : color;
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        if (output != attached || width != target.width || height != target.height) {
            width = target.width;
            height = target.height;
            attached = output;
            if (output == color) {
                glBindTexture(GL_TEXTURE_2D, color);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA,
                             GL_UNSIGNED_BYTE, nullptr);
            }
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, output, 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                throw std::runtime_error("Incomplete engine framebuffer");
        }
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glColorMask(true, true, true, true);
        glViewport(0, 0, width, height);
        glUseProgram(program);
        glBindVertexArray(vao);
        glUniform2f(glGetUniformLocation(program, "size"), float(width), float(height));
        glUniform1f(glGetUniformLocation(program, "angle"), angle);
        glDrawArrays(GL_TRIANGLES, 0, 3);
#ifdef WITH_BGFX
        if (meter)
            meter->draw(output, width, height, angle);
#endif
        if (output != color)
            return;
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        target.upload([&](std::span<std::byte> dest) {
            glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, dest.data());
        });
    }
#else
  public:
    void render(const gui::Framebuffer& target, float angle) {
        auto* cmd = SDL_AcquireGPUCommandBuffer(target.device);
        if (!cmd)
            throw std::runtime_error(SDL_GetError());
        SDL_GPUColorTargetInfo info{};
        info.texture = target.texture;
        info.load_op = SDL_GPU_LOADOP_CLEAR;
        info.store_op = SDL_GPU_STOREOP_STORE;
        info.clear_color = {.12f, .28f + .1f * SDL_sinf(angle), .58f, 1};
        auto* pass = SDL_BeginGPURenderPass(cmd, &info, 1, nullptr);
        SDL_EndGPURenderPass(pass);
        if (!SDL_SubmitGPUCommandBuffer(cmd))
            throw std::runtime_error(SDL_GetError());
    }
#endif
};
