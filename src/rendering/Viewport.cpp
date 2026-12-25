#ifdef GUI_OPENGL
#include "OpenGL.h"
#endif
#include "Viewport.h"
#include <stdexcept>

namespace gui {
ViewportBuffer::~ViewportBuffer() {
    if (frame.transfer_)
        SDL_ReleaseGPUTransferBuffer(frame.device, frame.transfer_);
    if (frame.texture)
        SDL_ReleaseGPUTexture(frame.device, frame.texture);
}
void ViewportBuffer::resize(SDL_GPUDevice* device, Uint32 w, Uint32 h) {
    if (frame.width == w && frame.height == h)
        return;
    if (!w || !h || Uint64(w) * h > UINT32_MAX / 4)
        throw std::length_error("Invalid viewport dimensions");
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    info.width = w;
    info.height = h;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    auto* texture = SDL_CreateGPUTexture(device, &info);
    if (!texture)
        throw std::runtime_error(SDL_GetError());
    if (frame.texture)
        SDL_ReleaseGPUTexture(device, frame.texture);
    if (frame.transfer_)
        SDL_ReleaseGPUTransferBuffer(device, frame.transfer_);
    frame.transfer_ = nullptr;
    frame.device = device;
    frame.texture = texture;
    frame.width = w;
    frame.height = h;
}

void Framebuffer::upload(std::span<const std::byte> rgba, size_t pitch) const {
    const size_t row = width * 4;
    if (!pitch)
        pitch = row;
    if (pitch < row || rgba.size() < row || (rgba.size() - row) / pitch < height - 1)
        throw std::invalid_argument("Expected at least one RGBA8 row per framebuffer line");
    upload([&](std::span<std::byte> out) {
        for (size_t y = 0; y < height; y++)
            SDL_memcpy(out.data() + y * row, rgba.data() + y * pitch, row);
    });
}

void Framebuffer::upload(const std::function<void(std::span<std::byte>)>& write) const {
#ifdef GUI_OPENGL
    if (glTexture)
        return uploadGL(*this, write);
#endif
    const auto bytes = width * height * 4;
    if (!transfer_) {
        SDL_GPUTransferBufferCreateInfo info{};
        info.size = bytes;
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        transfer_ = SDL_CreateGPUTransferBuffer(device, &info);
        if (!transfer_)
            throw std::runtime_error(SDL_GetError());
    }
    auto* dest = static_cast<std::byte*>(SDL_MapGPUTransferBuffer(device, transfer_, true));
    if (!dest)
        throw std::runtime_error(SDL_GetError());
    try {
        write({dest, bytes});
    } catch (...) {
        SDL_UnmapGPUTransferBuffer(device, transfer_);
        throw;
    }
    SDL_UnmapGPUTransferBuffer(device, transfer_);
    auto* cmd = SDL_AcquireGPUCommandBuffer(device);
    if (!cmd)
        throw std::runtime_error(SDL_GetError());
    SDL_GPUTextureTransferInfo src{};
    src.transfer_buffer = transfer_;
    SDL_GPUTextureRegion region{};
    region.texture = texture;
    region.w = width;
    region.h = height;
    region.d = 1;
    auto* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_UploadToGPUTexture(copy, &src, &region, true);
    SDL_EndGPUCopyPass(copy);
    if (!SDL_SubmitGPUCommandBuffer(cmd))
        throw std::runtime_error(SDL_GetError());
}
} // namespace gui
