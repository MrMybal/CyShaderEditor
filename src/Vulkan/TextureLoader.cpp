#include "TextureLoader.h"
#include <CyShaderEditor/VulkanPreviewEngine.h>
#include <cmath>
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_write.h>
namespace CyShaderEditor {
TexturePixels loadTexture(const fs::path &p) {
    TexturePixels t;
    int channels = 0;
    float *pixels = stbi_loadf(p.string().c_str(), &t.width, &t.height, &channels, 4);
    if (!pixels)
        throw std::runtime_error("Cannot load texture: " + p.string());
    std::unique_ptr<float, decltype(&stbi_image_free)> owned(pixels, stbi_image_free);
    if (t.width <= 0 || t.height <= 0 || t.width > 8192 || t.height > 8192)
        throw std::runtime_error("Texture exceeds preview budget");
    t.rgba.assign(pixels,
                  pixels + static_cast<std::size_t>(t.width) * static_cast<std::size_t>(t.height) * 4);
    return t;
}
PixelSample PreviewFrame::pixel(int x, int y) const {
    PixelSample p;
    if (x < 0 || y < 0 || x >= width || y >= height || rgba.empty())
        return p;
    const auto offset =
        (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4;
    for (int i = 0; i < 4; ++i) {
        p.rgba[i] = rgba[offset + static_cast<std::size_t>(i)];
        p.nan |= std::isnan(p.rgba[i]);
        p.infinite |= std::isinf(p.rgba[i]);
    }
    p.luminance = p.rgba[0] * 0.2126f + p.rgba[1] * 0.7152f + p.rgba[2] * 0.0722f;
    return p;
}
std::vector<std::uint32_t> PreviewFrame::display(PreviewChannel channel, bool checker) const {
    std::vector<std::uint32_t> result(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            auto p = pixel(x, y);
            auto c = p.rgba;
            if (p.nan || p.infinite)
                c = {1, 0, 1, 1};
            else if (channel >= PreviewChannel::R && channel <= PreviewChannel::A) {
                const auto v = c[static_cast<std::size_t>(channel) - 1];
                c = {v, v, v, 1};
            } else if (channel == PreviewChannel::Luminance)
                c = {p.luminance, p.luminance, p.luminance, 1};
            else if (channel == PreviewChannel::FalseColor) {
                float t = std::clamp((std::log2(std::max(p.luminance, 0.00001f)) + 8) / 12, 0.0f, 1.0f);
                c = {std::clamp(2 * t, 0.0f, 1.0f), std::clamp(2 - std::abs(t - 0.5f) * 4, 0.0f, 1.0f),
                     std::clamp(2 - 2 * t, 0.0f, 1.0f), 1};
            } else if (channel == PreviewChannel::NaN)
                c = {0.05f, 0.05f, 0.05f, 1};
            if (checker) {
                const float bg = ((x / 16 + y / 16) % 2) ? 0.16f : 0.28f;
                for (int i = 0; i < 3; ++i)
                    c[i] = c[i] * std::clamp(c[3], 0.0f, 1.0f) + bg * (1 - std::clamp(c[3], 0.0f, 1.0f));
            }
            std::uint32_t packed = 0xff000000;
            for (int i = 0; i < 3; ++i) {
                float value = std::max(c[i], 0.0f);
                if (channel == PreviewChannel::RGB)
                    value = std::pow(value, 1.0f / 2.2f);
                packed |= static_cast<std::uint32_t>(std::clamp(value, 0.0f, 1.0f) * 255 + 0.5f) << (8 * i);
            }
            result[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                   static_cast<std::size_t>(x)] = packed;
        }
    return result;
}
void PreviewFrame::capture(const fs::path &path, bool hdr) const {
    int ok = 0;
    if (hdr)
        ok = stbi_write_hdr(path.string().c_str(), width, height, 4, rgba.data());
    else {
        auto pixels = display();
        ok = stbi_write_png(path.string().c_str(), width, height, 4, pixels.data(), width * 4);
    }
    if (!ok)
        throw std::runtime_error("Capture failed: " + path.string());
}
} // namespace CyShaderEditor
