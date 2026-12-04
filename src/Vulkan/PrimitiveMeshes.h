#pragma once
#include <CyShaderEditor/Project.h>
#include <array>
namespace CyShaderEditor {
struct MeshVertex {
    std::array<float, 3> position, normal;
    std::array<float, 2> uv;
};
std::vector<MeshVertex> primitiveMesh(std::string_view);
} // namespace CyShaderEditor
