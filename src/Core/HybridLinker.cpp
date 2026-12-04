#include <CyNodalGraphShader/Generator/Backends/GlslBackend.h>
#include <CyNodalGraphShader/Generator/Backends/HlslBackend.h>
#include <CyNodalGraphShader/Generator/Backends/SlangBackend.h>
#include <CyNodalGraphShader/Serialization.h>
#include <CyNodalGraphShader/Specs/LwcSpec.h>
#include <CyShaderEditor/HybridLinker.h>
#include <mutex>
#include <regex>
namespace CyShaderEditor {
CyNodalGraphShader::ShaderGraphGenerator makeGenerator() {
    using namespace CyNodalGraphShader;
    ShaderGraphGenerator g;
    g.conversions.add(std::make_shared<LwcConversionRule>());
    g.backends.add(std::make_shared<SlangBackend>());
    g.backends.add(std::make_shared<GlslBackend>());
    g.backends.add(std::make_shared<HlslBackend>());
    return g;
}
ProjectIncludeResolver::ProjectIncludeResolver(fs::path root, std::vector<std::string> paths)
    : root_(fs::absolute(std::move(root)).lexically_normal()), search_(std::move(paths)) {}
std::string ProjectIncludeResolver::key(const fs::path &p) const {
    return (p.is_absolute() ? p : root_ / p).lexically_normal().generic_string();
}
void ProjectIncludeResolver::setBuffer(const fs::path &p, std::string text) {
    std::unique_lock lock(mutex_);
    buffers_[key(p)] = std::move(text);
}
void ProjectIncludeResolver::closeBuffer(const fs::path &p) {
    std::unique_lock lock(mutex_);
    buffers_.erase(key(p));
}
void ProjectIncludeResolver::setGraph(const fs::path &p, CyNodalGraphShader::NodeGraph g) {
    std::unique_lock lock(mutex_);
    graphs_[key(p)] = std::move(g);
}
std::shared_ptr<ProjectIncludeResolver> ProjectIncludeResolver::snapshot() const {
    std::shared_lock lock(mutex_);
    auto r = std::make_shared<ProjectIncludeResolver>(root_, search_);
    r->buffers_ = buffers_;
    r->graphs_ = graphs_;
    r->libraries_ = libraries_;
    return r;
}
void ProjectIncludeResolver::setLibraries(
    std::shared_ptr<const CyNodalGraphShader::ShaderLibraryRegistry> libraries) {
    std::unique_lock lock(mutex_);
    libraries_ = std::move(libraries);
}
std::optional<CyShaderConverter::IncludeResult>
ProjectIncludeResolver::Resolve(std::string_view request, std::string_view parent, bool) const {
    std::vector<fs::path> candidates;
    if (!parent.empty())
        candidates.push_back(fs::path(parent).parent_path() / request);
    candidates.push_back(root_ / request);
    for (const auto &p : search_)
        candidates.push_back(root_ / p / request);
    for (const auto &path : candidates) {
        auto canonical = key(path);
        std::string contents;
        bool found = false;
        {
            std::shared_lock lock(mutex_);
            auto b = buffers_.find(canonical);
            if (b != buffers_.end()) {
                contents = b->second;
                found = true;
            }
        }
        if (!found && fs::is_regular_file(canonical)) {
            contents = readText(canonical);
            found = true;
        }
        if (!found) {
            auto graphFile = fs::path(canonical);
            const auto ext = graphFile.extension().string();
            graphFile.replace_extension();
            if (graphFile.extension() == ".gen" && (ext == ".slang" || ext == ".hlsl" || ext == ".glsl")) {
                graphFile.replace_extension(".cygraph");
                std::optional<CyNodalGraphShader::NodeGraph> graph;
                {
                    std::shared_lock lock(mutex_);
                    auto it = graphs_.find(key(graphFile));
                    if (it != graphs_.end())
                        graph = it->second;
                    else if (auto buf = buffers_.find(key(graphFile)); buf != buffers_.end())
                        graph = parseGraph(buf->second);
                }
                if (!graph && fs::is_regular_file(graphFile))
                    graph = parseGraph(readText(graphFile));
                if (graph) {
                    auto generator = makeGenerator();
                    {
                        std::shared_lock lock(mutex_);
                        if (libraries_)
                            generator.libraries = *libraries_;
                    }
                    CyNodalGraphShader::GenerationOptions opt;
                    opt.backend.mode = CyNodalGraphShader::EmissionMode::CallableModule;
                    opt.language = ext == ".glsl"   ? CyNodalGraphShader::ShaderLanguage::Glsl
                                   : ext == ".hlsl" ? CyNodalGraphShader::ShaderLanguage::Hlsl
                                                    : CyNodalGraphShader::ShaderLanguage::Slang;
                    auto shader = generator.generate(*graph, opt);
                    if (!shader.success)
                        throw std::runtime_error("Graph module generation failed: " + graphFile.string());
                    contents = shader.source;
                    if (ext == ".glsl") {
                        const std::regex version(R"((^|\n)[ \t]*#version[^\n]*)");
                        contents = std::regex_replace(contents, version, "$1");
                    }
                    if (ext == ".hlsl") {
                        const std::regex withSpace(
                            R"((^|\n)([^\n]*:\s*register\([buts](\d+),\s*space(\d+)\)))");
                        contents = std::regex_replace(contents, withSpace, "$1[[vk::binding($3,$4)]] $2");
                        const std::regex registers(R"((^|\n)([^\n]*:\s*register\([buts](\d+)\)))");
                        contents = std::regex_replace(contents, registers, "$1[[vk::binding($3,0)]] $2");
                    }
                    found = true;
                }
            }
        }
        if (found) {
            std::unique_lock lock(mutex_);
            dependencies_[canonical].insert(std::string(parent));
            return CyShaderConverter::IncludeResult{canonical, std::move(contents)};
        }
    }
    return {};
}
std::set<std::string> ProjectIncludeResolver::dependents(const fs::path &p) const {
    std::shared_lock lock(mutex_);
    auto it = dependencies_.find(key(p));
    return it == dependencies_.end() ? std::set<std::string>{} : it->second;
}
void ProjectIncludeResolver::exposeFunctions(const fs::path &p, std::string_view source,
                                             CyNodalGraphShader::ShaderLibraryRegistry &registry) const {
    // Only explicit scalar/vector functions are candidates. Shader frontends
    // remain the type authority.
    const std::regex function(
        R"(\b(float[1-4]?|half[1-4]?|int[1-4]?|uint[1-4]?)\s+([A-Za-z_]\w*)\s*\(([^()]*)\)\s*\{)");
    const std::regex parameter(R"(\b(float[1-4]?|half[1-4]?|int[1-4]?|uint[1-4]?)\s+[A-Za-z_]\w*)");
    auto type = [](const std::string &s) {
        auto t = CyNodalGraphShader::Float();
        if (s.back() >= '1' && s.back() <= '4')
            t.rows = static_cast<std::uint8_t>(s.back() - '0');
        if (s.starts_with("uint"))
            t.base = CyNodalGraphShader::BaseType::UInt;
        else if (s.starts_with("int"))
            t.base = CyNodalGraphShader::BaseType::Int;
        else if (s.starts_with("half"))
            t.base = CyNodalGraphShader::BaseType::Half;
        return t;
    };
    const std::string text(source);
    for (auto it = std::sregex_iterator(text.begin(), text.end(), function); it != std::sregex_iterator();
         ++it) {
        auto m = *it;
        CyNodalGraphShader::ShaderFunction f;
        f.id = p.generic_string() + ":" + m[2].str();
        f.name = m[2];
        f.result = type(m[1]);
        auto args = m[3].str();
        for (auto a = std::sregex_iterator(args.begin(), args.end(), parameter); a != std::sregex_iterator();
             ++a)
            f.parameters.push_back(type((*a)[1]));
        auto lang = languageFor(p);
        auto ng = lang == CyShaderConverter::ShaderLanguage::Glsl ? CyNodalGraphShader::ShaderLanguage::Glsl
                  : lang == CyShaderConverter::ShaderLanguage::Hlsl
                      ? CyNodalGraphShader::ShaderLanguage::Hlsl
                      : CyNodalGraphShader::ShaderLanguage::Slang;
        f.dependencies[ng] = "#include \"" + p.generic_string() + "\"";
        if (!registry.find(f.id))
            registry.add(std::move(f));
    }
}
} // namespace CyShaderEditor
