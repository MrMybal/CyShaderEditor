#include <CyNodalGraphShader/Serialization.h>
#include <CyShaderEditor/Project.h>
#include <fstream>
#include <set>

namespace CyShaderEditor {
std::string readText(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    if (!f)
        throw std::runtime_error("Cannot read " + p.string());
    return {std::istreambuf_iterator<char>(f), {}};
}
void writeText(const fs::path &p, std::string_view text) {
    if (p.has_parent_path())
        fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary);
    f.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!f)
        throw std::runtime_error("Cannot write " + p.string());
}
static Json toJson(const ShaderProject &p) {
    Json j = {{"version", p.version},           {"name", p.name},
              {"previewMode", p.previewMode},   {"defaultLanguage", p.defaultLanguage},
              {"includePaths", p.includePaths}, {"graphs", p.graphs},
              {"parameters", p.parameters},     {"textures", p.textures},
              {"defines", Json::array()},       {"passes", Json::array()}};
    for (const auto &d : p.defines)
        j["defines"].push_back({{"name", d.name}, {"value", d.value}});
    for (const auto &d : p.passes)
        j["passes"].push_back({{"name", d.name},
                               {"kind", d.kind},
                               {"vertex", d.vertex},
                               {"fragment", d.fragment},
                               {"compute", d.compute},
                               {"entryVertex", d.entryVertex},
                               {"entryFragment", d.entryFragment},
                               {"entryCompute", d.entryCompute},
                               {"renderTarget", d.renderTarget}});
    return j;
}
ShaderProject ShaderProject::parse(std::string_view text) {
    const auto j = Json::parse(text);
    ShaderProject p;
    if (!j.is_object() || j.at("version") != 1)
        throw std::invalid_argument("Unsupported .cyshaderproj version");
    p.name = j.at("name").get<std::string>();
    if (p.name.empty())
        throw std::invalid_argument("Project name is empty");
    p.previewMode = j.value("previewMode", p.previewMode);
    p.defaultLanguage = j.value("defaultLanguage", p.defaultLanguage);
    const std::set<std::string> modes = {"Frame2D", "Mesh3D", "UiFrame", "ComputeLab", "MultiPass"};
    if (!modes.contains(p.previewMode))
        throw std::invalid_argument("Invalid previewMode");
    if (p.defaultLanguage != "Slang" && p.defaultLanguage != "GLSL" && p.defaultLanguage != "HLSL")
        throw std::invalid_argument("Invalid defaultLanguage");
    p.includePaths = j.value("includePaths", p.includePaths);
    p.graphs = j.value("graphs", p.graphs);
    for (const auto &d : j.value("defines", Json::array()))
        p.defines.push_back({d.at("name").get<std::string>(), d.value("value", std::string{"1"})});
    std::set<std::string> names;
    for (const auto &d : j.at("passes")) {
        PassDesc v;
        v.name = d.at("name").get<std::string>();
        v.kind = d.value("kind", v.kind);
        if (!names.insert(v.name).second)
            throw std::invalid_argument("Duplicate pass: " + v.name);
        v.vertex = d.value("vertex", v.vertex);
        v.fragment = d.value("fragment", v.fragment);
        v.compute = d.value("compute", v.compute);
        v.entryVertex = d.value("entryVertex", v.entryVertex);
        v.entryFragment = d.value("entryFragment", v.entryFragment);
        v.entryCompute = d.value("entryCompute", v.entryCompute);
        v.renderTarget = d.value("renderTarget", v.renderTarget);
        if ((v.kind == "Compute" && v.compute.empty()) || (v.kind == "Graphics" && v.fragment.empty()) ||
            (v.kind != "Graphics" && v.kind != "Compute"))
            throw std::invalid_argument("Invalid pass source/kind");
        p.passes.push_back(std::move(v));
    }
    if (p.passes.empty())
        throw std::invalid_argument("Project requires at least one pass");
    p.parameters = j.value("parameters", p.parameters);
    p.textures = j.value("textures", p.textures);
    if (!p.parameters.is_object() || !p.textures.is_object())
        throw std::invalid_argument("Parameters and textures must be objects");
    return p;
}
std::string ShaderProject::serialize() const { return toJson(*this).dump(2) + "\n"; }
ShaderProject ShaderProject::load(const fs::path &p) { return parse(readText(p)); }
void ShaderProject::save(const fs::path &p) const {
    const auto text = serialize();
    (void)parse(text);
    auto temp = p;
    temp += ".tmp";
    writeText(temp, text);
    std::error_code ec;
    fs::rename(temp, p, ec);
    if (ec) {
        fs::copy_file(temp, p, fs::copy_options::overwrite_existing);
        fs::remove(temp);
    }
}
CyShaderConverter::ShaderLanguage languageFor(const fs::path &p) {
    auto e = p.extension().string();
    return e == ".glsl"   ? CyShaderConverter::ShaderLanguage::Glsl
           : e == ".hlsl" ? CyShaderConverter::ShaderLanguage::Hlsl
                          : CyShaderConverter::ShaderLanguage::Slang;
}
std::vector<std::string> templateNames() {
    return {"SlangPBR", "GLSLShadertoy", "HLSLCompute", "NodalMaterial", "NodalUI", "HybridGraphCode"};
}
ShaderProject createTemplate(std::string_view name, const fs::path &directory) {
    ShaderProject p;
    p.name = name;
    p.includePaths = {"."};
    PassDesc pass;
    const auto names = templateNames();
    if (std::find(names.begin(), names.end(), name) == names.end())
        throw std::invalid_argument("Unknown template");
    if (name == "GLSLShadertoy") {
        p.defaultLanguage = "GLSL";
        pass.fragment = "main.frag.glsl";
        writeText(directory / pass.fragment, R"(#version 450
layout(set=0,binding=0) uniform Parameters { float iTime; float uExposure; vec2 iResolution; vec4 uTint; } params;
// uExposure @range(0.1,4.0)
// uTint @color
layout(location=0) out vec4 color;
void main() { vec2 uv=gl_FragCoord.xy/params.iResolution; color=vec4((0.5+0.5*cos(params.iTime+uv.xyx+vec3(0,2,4)))*params.uTint.rgb*params.uExposure,1); }
)");
    } else if (name == "HLSLCompute") {
        p.defaultLanguage = "HLSL";
        p.previewMode = "ComputeLab";
        pass.kind = "Compute";
        pass.compute = "main.comp.hlsl";
        writeText(
            directory / pass.compute,
            R"([[vk::binding(0,0)]] cbuffer Parameters : register(b0) { float iTime; float uExposure; float2 iResolution; float4 uTint; };
[[vk::binding(1,0)]] RWTexture2D<float4> outputImage : register(u1);
[[vk::binding(2,0)]] RWStructuredBuffer<float4> outputData : register(u2);
// uExposure @range(0.1,4.0)
[numthreads(8,8,1)]
void main(uint3 id : SV_DispatchThreadID) { if(any(id.xy >= uint2(iResolution))) return; float2 uv=(float2(id.xy)+0.5)/iResolution; float4 c=float4(uv,0.5+0.5*sin(iTime),1)*uExposure; outputImage[id.xy]=c; outputData[id.y*uint(iResolution.x)+id.x]=c; }
)");
    } else if (name == "SlangPBR") {
        p.previewMode = "Mesh3D";
        pass.fragment = "main.frag.slang";
        writeText(
            directory / pass.fragment,
            R"(struct Parameters { float iTime; float uExposure; float2 iResolution; float4 uTint; float uRoughness; };
[[vk::binding(0,0)]] ConstantBuffer<Parameters> params;
// uExposure @range(0.1,4.0)
// uRoughness @range(0.02,1.0)
// uTint @color
[shader("fragment")]
float4 main(float3 normal : NORMAL, float2 uv : TEXCOORD0) : SV_Target { float3 n=normalize(normal); float3 l=normalize(float3(-0.4,0.7,1)); float d=max(dot(n,l),0); float spec=pow(max(dot(reflect(-l,n),float3(0,0,1)),0),2+126*(1-params.uRoughness)); return float4((params.uTint.rgb*(0.1+d*0.8)+spec*0.35)*params.uExposure,1); }
)");
    } else {
        using namespace CyNodalGraphShader;
        NodeGraph g;
        g.name = "Surface";
        auto color =
            g.uniform("uTint", name == "NodalMaterial" ? Float(3, SemanticTag::ColorLinear) : Float(4));
        g.at(color).x = -180;
        g.at(color).y = 50;
        g.outputs[name == "NodalMaterial" ? "BaseColor" : "OutColor"] = color;
        if (name == "NodalMaterial") {
            g.outputs["Roughness"] = g.uniform("uRoughness");
            g.outputs["Metallic"] = g.constant(Value(0));
            g.outputs["Normal"] = g.constant(Value{0, 0, 1}, Float(3, SemanticTag::WorldNormal));
            g.outputs["Emissive"] = g.constant(Value{0, 0, 0}, Float(3, SemanticTag::ColorLinear));
            g.outputs["Opacity"] = g.constant(Value(1));
            int row = 0;
            for (auto &[id, node] : g.nodes) {
                (void)id;
                node.x = (row % 2) * 230 - 230;
                node.y = (row / 2) * 125;
                ++row;
            }
        }
        p.graphs = {"Surface.cygraph"};
        writeText(directory / p.graphs[0], serialize(g));
        if (name == "HybridGraphCode") {
            pass.fragment = "main.frag.slang";
            writeText(directory / pass.fragment, R"(#include "Surface.gen.slang"
[shader("fragment")]
float4 main() : SV_Target { GraphInput input=(GraphInput)0; GraphOutput result=EvalGraph(input); return result.OutColor; }
)");
        } else {
            pass.fragment = "Surface.cygraph";
            p.previewMode = name == "NodalUI" ? "UiFrame" : "Mesh3D";
        }
    }
    p.parameters = {{"uExposure", 1.0}, {"uRoughness", 0.35}, {"uTint", {0.85, 0.25, 0.15, 1.0}}};
    p.passes = {pass};
    p.save(directory / (p.name + ".cyshaderproj"));
    return p;
}
} // namespace CyShaderEditor
