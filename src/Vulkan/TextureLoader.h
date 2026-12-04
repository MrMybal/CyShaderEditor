#pragma once
#include <CyShaderEditor/Project.h>
namespace CyShaderEditor {
struct TexturePixels {
    int width = 0, height = 0;
    std::vector<float> rgba;
};
TexturePixels loadTexture(const fs::path &);
} // namespace CyShaderEditor
