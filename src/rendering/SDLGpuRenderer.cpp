#include "Compose.h"
#include <algorithm>
#include "Effects.h"
#include <gui/rendering/SDLGpuRenderer.h>
#include <memory>
#include <stdexcept>

namespace gui {
namespace {
#ifdef __APPLE__
constexpr char effectsCode[] =
#include "../../shaders/effects.metal.inc"
    ;
constexpr auto format = SDL_GPU_SHADERFORMAT_MSL;
constexpr char metal[] =
#include "../../shaders/rect.metal.inc"
    ;
constexpr auto& vertex = metal;
constexpr auto& fragment = metal;
#else
constexpr Uint32 effectsCode[] =
#include "effects.frag.inc"
    ;
constexpr auto format = SDL_GPU_SHADERFORMAT_SPIRV;
constexpr Uint32 vertex[] =
#include "rect.vert.inc"
    ;
constexpr Uint32 fragment[] =
#include "rect.frag.inc"
    ;

#endif
template <class T> T check(T value) {
    if (!value)
        throw std::runtime_error(SDL_GetError());
    return value;
}

SDL_FColor rgba(Color c) { return {c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f}; }

SDL_GPUGraphicsPipeline* createPipeline(SDL_GPUDevice* device, SDL_Window* window,
                                        bool effects = false) {
    auto release = [device](SDL_GPUShader* s) { SDL_ReleaseGPUShader(device, s); };
    auto shader = [&](const auto& code, SDL_GPUShaderStage stage) {
        SDL_GPUShaderCreateInfo info{};
        info.code = reinterpret_cast<const Uint8*>(code);
        info.code_size = sizeof(code);
#ifdef __APPLE__
        info.entrypoint = stage == SDL_GPU_SHADERSTAGE_VERTEX ? "rectVertex"
                          : effects                           ? "effects"
                                                              : "rectFragment";
#else
        info.entrypoint = "main";
#endif
        info.format = format;
        info.stage = stage;
        info.num_uniform_buffers = stage == SDL_GPU_SHADERSTAGE_VERTEX || effects ? 1 : 0;
        info.num_samplers = effects && stage == SDL_GPU_SHADERSTAGE_FRAGMENT ? 1 : 0;
        return std::unique_ptr<SDL_GPUShader, decltype(release)>(
            check(SDL_CreateGPUShader(device, &info)), release);
    };
    auto vs = shader(vertex, SDL_GPU_SHADERSTAGE_VERTEX);
    auto fs = effects ? shader(effectsCode, SDL_GPU_SHADERSTAGE_FRAGMENT)
                      : shader(fragment, SDL_GPU_SHADERSTAGE_FRAGMENT);

    SDL_GPUColorTargetDescription target{};
    target.format = effects ? SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM
                            : SDL_GetGPUSwapchainTextureFormat(device, window);
    auto& blend = target.blend_state;
    blend.enable_blend = true;
    blend.color_blend_op = blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    blend.src_color_blendfactor = effects ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    blend.dst_color_blendfactor = blend.dst_alpha_blendfactor =
        SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;

    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vs.get();
    info.fragment_shader = fs.get();
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    return check(SDL_CreateGPUGraphicsPipeline(device, &info));
}
} // namespace

SDLGpuRenderer::SDLGpuRenderer(Window& window)
    : window_(window.nativeHandle()), device_(check(SDL_CreateGPUDevice(format, false, nullptr))) {
    if (!SDL_ClaimWindowForGPUDevice(device_, window_)) {
        std::runtime_error error(SDL_GetError());
        SDL_DestroyGPUDevice(device_);
        throw error;
    }
    try {
        pipeline_ = createPipeline(device_, window_);
    } catch (...) {
        SDL_ReleaseWindowFromGPUDevice(device_, window_);
        SDL_DestroyGPUDevice(device_);
        throw;
    }
}

SDLGpuRenderer::~SDLGpuRenderer() {
    compositor_.reset();
    if (surface_)
        SDL_ReleaseGPUTexture(device_, surface_);
    if (upload_)
        SDL_ReleaseGPUTransferBuffer(device_, upload_);
    SDL_ReleaseGPUGraphicsPipeline(device_, pipeline_);
    SDL_ReleaseWindowFromGPUDevice(device_, window_);
    SDL_DestroyGPUDevice(device_);
}

void SDLGpuRenderer::render(const DrawList& list, Color background) {
    auto* cmd = check(SDL_AcquireGPUCommandBuffer(device_));
    SDL_GPUColorTargetInfo target{};
    Uint32 width{}, height{};
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window_, &target.texture, &width, &height)) {
        std::runtime_error error(SDL_GetError());
        SDL_CancelGPUCommandBuffer(cmd);
        throw error;
    }
    if (target.texture) {
        target.clear_color = rgba(background);
        target.load_op = SDL_GPU_LOADOP_CLEAR;
        target.store_op = SDL_GPU_STOREOP_STORE;
        auto* pass = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(pass, pipeline_);
        const float dx = 2.f / width, dy = -2.f / height;
        for (auto [rect, color, clip] : list.commands()) {
            // Match the two vec4 fields in rect.vert.
            struct Uniform {
                float x, y, w, h;
                SDL_FColor tint;
            };
            const Uniform data{rect.x * dx - 1, rect.y * dy + 1, rect.width * dx, rect.height * dy,
                               rgba(color)};
            if (clip.width > 0 && clip.height > 0) {
                const SDL_Rect scissor{int(clip.x), int(clip.y), int(clip.width), int(clip.height)};
                SDL_SetGPUScissor(pass, &scissor);
            } else {
                SDL_SetGPUScissor(pass, nullptr);
            }
            SDL_PushGPUVertexUniformData(cmd, 0, &data, sizeof(data));
            SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
        }
        SDL_EndGPURenderPass(pass);
    }
    check(SDL_SubmitGPUCommandBuffer(cmd));
}
} // namespace gui

namespace gui {
void SDLGpuRenderer::presentBGRA(const void* pixels, Uint32 w, Uint32 h) {
    if (!w || !h)
        return;
    if (Uint64(w) * h > UINT32_MAX / 4)
        throw std::length_error("UI surface too large");
    if (width_ != w || height_ != h) {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = w;
        info.height = h;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        auto* texture = check(SDL_CreateGPUTexture(device_, &info));
        SDL_GPUTransferBufferCreateInfo buffer{};
        buffer.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        buffer.size = w * h * 4;
        auto* transfer = SDL_CreateGPUTransferBuffer(device_, &buffer);
        if (!transfer) {
            SDL_ReleaseGPUTexture(device_, texture);
            throw std::runtime_error(SDL_GetError());
        }
        if (surface_)
            SDL_ReleaseGPUTexture(device_, surface_);
        if (upload_)
            SDL_ReleaseGPUTransferBuffer(device_, upload_);
        surface_ = texture;
        upload_ = transfer;
        width_ = w;
        height_ = h;
    }
    SDL_memcpy(check(SDL_MapGPUTransferBuffer(device_, upload_, true)), pixels, w * h * 4);
    SDL_UnmapGPUTransferBuffer(device_, upload_);
    auto* cmd = check(SDL_AcquireGPUCommandBuffer(device_));
    SDL_GPUBlitInfo blit{};
    auto& dst = blit.destination;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window_, &dst.texture, &dst.w, &dst.h)) {
        std::runtime_error error(SDL_GetError());
        SDL_CancelGPUCommandBuffer(cmd);
        throw error;
    }
    if (dst.texture) {
        auto* copy = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureTransferInfo src{};
        src.transfer_buffer = upload_;
        SDL_GPUTextureRegion region{};
        region.texture = surface_;
        region.w = w;
        region.h = h;
        region.d = 1;
        SDL_UploadToGPUTexture(copy, &src, &region, true);
        SDL_EndGPUCopyPass(copy);
        blit.source.texture = surface_;
        blit.source.w = w;
        blit.source.h = h;
        blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
        SDL_BlitGPUTexture(cmd, &blit);
    }
    check(SDL_SubmitGPUCommandBuffer(cmd));
}
} // namespace gui

namespace gui {
Compositor& SDLGpuRenderer::compositor() {
    if (!compositor_)
        compositor_ = std::make_unique<Compositor>(device_);
    return *compositor_;
}
Compositor::Compositor(SDL_GPUDevice* d) : device(d) {
    pipeline = createPipeline(d, nullptr, true);
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.address_mode_u = info.address_mode_v = info.address_mode_w =
        SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler = SDL_CreateGPUSampler(device, &info);
    if (!sampler) {
        SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
        throw std::runtime_error(SDL_GetError());
    }
}
Compositor::~Compositor() {
    for (auto* t : {target, scratch, overlay, blurred})
        if (t)
            SDL_ReleaseGPUTexture(device, t);
    if (staging)
        SDL_ReleaseGPUTransferBuffer(device, staging);
    SDL_ReleaseGPUSampler(device, sampler);
    SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
}
void Compositor::resize(Uint32 w, Uint32 h) {
    if (w == width && h == height)
        return;
    if (Uint64(w) * h > UINT32_MAX / 4)
        throw std::length_error("UI surface too large");
    width = height = 0;
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    info.width = w;
    info.height = h;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    for (auto** t : {&target, &scratch, &overlay, &blurred}) {
        auto* next = check(SDL_CreateGPUTexture(device, &info));
        if (*t)
            SDL_ReleaseGPUTexture(device, *t);
        *t = next;
    }
    SDL_GPUTransferBufferCreateInfo transfer{};
    transfer.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    transfer.size = w * h * 4;
    auto* next = check(SDL_CreateGPUTransferBuffer(device, &transfer));
    if (staging)
        SDL_ReleaseGPUTransferBuffer(device, staging);
    staging = next;
    width = w;
    height = h;
}

void Compositor::present(SDL_Window* window, const Effects& frame, cairo_surface_t* text) {
    resize(cairo_image_surface_get_width(text), cairo_image_surface_get_height(text));
    auto* cmd = check(SDL_AcquireGPUCommandBuffer(device));
    SDL_GPURenderPass* pass = nullptr;
    auto end = [&] {
        if (pass) {
            SDL_EndGPURenderPass(pass);
            pass = nullptr;
        }
    };
    auto begin = [&](SDL_GPUTexture* texture, bool clear) {
        SDL_GPUColorTargetInfo info{};
        info.texture = texture;
        info.load_op = clear ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        info.store_op = SDL_GPU_STOREOP_STORE;
        info.cycle = clear;
        pass = SDL_BeginGPURenderPass(cmd, &info, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
    };
    auto upload = [&](const void* pixels, Rect r) {
        end();
        auto* data = SDL_MapGPUTransferBuffer(device, staging, true);
        if (!data) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw std::runtime_error(SDL_GetError());
        }
        SDL_memcpy(data, pixels, Uint32(r.width) * Uint32(r.height) * 4);
        SDL_UnmapGPUTransferBuffer(device, staging);
        auto* copy = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureTransferInfo src{};
        src.transfer_buffer = staging;
        SDL_GPUTextureRegion region{};
        region.texture = overlay;
        region.x = Uint32(r.x);
        region.y = Uint32(r.y);
        region.w = Uint32(r.width);
        region.h = Uint32(r.height);
        region.d = 1;
        SDL_UploadToGPUTexture(copy, &src, &region, true);
        SDL_EndGPUCopyPass(copy);
    };
    using detail::Params;
    auto draw = [&](Params p, SDL_GPUTexture* src, Rect b) {
        p.w = float(width);
        p.h = float(height);
        float vertexData[8] = {b.x * 2 / width - 1, 1 - b.y * 2 / height, b.width * 2 / width,
                               -(b.height * 2 / height)};
        SDL_GPUTextureSamplerBinding binding{src, sampler};
        SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
        SDL_PushGPUVertexUniformData(cmd, 0, vertexData, sizeof(vertexData));
        SDL_PushGPUFragmentUniformData(cmd, 0, &p, sizeof(p));
        SDL_DrawGPUPrimitives(pass, 6, 1, 0, 0);
    };
    detail::compose(frame, text, target, scratch, overlay, blurred, upload, begin, end, draw,
                    [](const EffectCommand& c) { return c.texture; });
    SDL_GPUBlitInfo blit{};
    auto& dst = blit.destination;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window, &dst.texture, &dst.w, &dst.h)) {
        std::runtime_error error(SDL_GetError());
        SDL_CancelGPUCommandBuffer(cmd);
        throw error;
    }
    if (dst.texture) {
        blit.source.texture = target;
        blit.source.w = width;
        blit.source.h = height;
        blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
        SDL_BlitGPUTexture(cmd, &blit);
    }
    check(SDL_SubmitGPUCommandBuffer(cmd));
}

void Compositor::capture(cairo_surface_t* surface) {
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = width * height * 4;
    auto release = [&](auto* b) { SDL_ReleaseGPUTransferBuffer(device, b); };
    std::unique_ptr<SDL_GPUTransferBuffer, decltype(release)> buffer(
        check(SDL_CreateGPUTransferBuffer(device, &info)), release);
    auto* cmd = check(SDL_AcquireGPUCommandBuffer(device));
    auto* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureRegion src{};
    src.texture = target;
    src.w = width;
    src.h = height;
    src.d = 1;
    SDL_GPUTextureTransferInfo dst{};
    dst.transfer_buffer = buffer.get();
    SDL_DownloadFromGPUTexture(copy, &src, &dst);
    SDL_EndGPUCopyPass(copy);
    auto* fence = check(SDL_SubmitGPUCommandBufferAndAcquireFence(cmd));
    bool ok = SDL_WaitForGPUFences(device, true, &fence, 1);
    SDL_ReleaseGPUFence(device, fence);
    check(ok);
    auto* data = check(SDL_MapGPUTransferBuffer(device, buffer.get(), false));
    cairo_surface_flush(surface);
    SDL_memcpy(cairo_image_surface_get_data(surface), data, info.size);
    SDL_UnmapGPUTransferBuffer(device, buffer.get());
    cairo_surface_mark_dirty(surface);
}
} // namespace gui
