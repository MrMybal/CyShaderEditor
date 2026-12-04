#pragma once
#include <CyNodalGraphShader/Serialization.h>
#include <CyShaderConverter/Converter.h>
#include <filesystem>
#include <map>
#include <nlohmann/json.hpp>

namespace CyShaderEditor {
inline CyNodalGraphShader::NodeGraph parseGraph(std::string_view text) {
    CyNodalGraphShader::NodeGraph graph;
    std::string error;
    if (!CyNodalGraphShader::deserialize(text, graph, error))
        throw std::invalid_argument(error);
    return graph;
}
namespace fs = std::filesystem;
using Json = nlohmann::json;
struct PassDesc {
    std::string name = "MainPass", kind = "Graphics", vertex, fragment, compute;
    std::string entryVertex = "main", entryFragment = "main", entryCompute = "main",
                renderTarget = "Swapchain";
};
struct ShaderProject {
    int version = 1;
    std::string name = "Untitled", previewMode = "Frame2D", defaultLanguage = "Slang";
    std::vector<std::string> includePaths, graphs;
    std::vector<CyShaderConverter::MacroDefine> defines;
    std::vector<PassDesc> passes;
    Json parameters = Json::object(), textures = Json::object();
    static ShaderProject parse(std::string_view);
    std::string serialize() const;
    static ShaderProject load(const fs::path &);
    void save(const fs::path &) const;
};
std::string readText(const fs::path &);
void writeText(const fs::path &, std::string_view);
CyShaderConverter::ShaderLanguage languageFor(const fs::path &);
std::vector<std::string> templateNames();
ShaderProject createTemplate(std::string_view name, const fs::path &directory);
} // namespace CyShaderEditor
