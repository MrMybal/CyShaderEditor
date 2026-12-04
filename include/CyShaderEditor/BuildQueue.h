#pragma once
#include "HybridLinker.h"
#include <condition_variable>
#include <deque>
#include <functional>
#include <thread>
namespace CyShaderEditor {
struct CompiledPassArtifact {
    std::vector<std::shared_ptr<const CompiledPassArtifact>> passes;
    std::uint64_t revision = 0;
    std::string path, source;
    CyShaderConverter::ConvertResult compiled;
    CyShaderConverter::ConvertResult vertex;
    std::map<CyShaderConverter::ShaderLanguage, std::string> translations;
    std::string optimizedDisassembly;
    CyNodalGraphShader::GeneratedShader graph;
    bool compute = false;
};
struct BuildRequest {
    std::vector<BuildRequest> passes;
    std::size_t selectedPass = 0;
    std::shared_ptr<const CyNodalGraphShader::ShaderLibraryRegistry> libraries;
    std::uint64_t revision = 0;
    std::string path, source, entry = "main", vertexSource, vertexPath, vertexEntry = "main";
    CyShaderConverter::ShaderStage stage = CyShaderConverter::ShaderStage::Fragment;
    std::shared_ptr<ProjectIncludeResolver> resolver;
    std::vector<CyShaderConverter::MacroDefine> defines;
    std::optional<CyNodalGraphShader::NodeGraph> graph;
    CyNodalGraphShader::GenerationOptions graphOptions;
};
CompiledPassArtifact compileShader(const BuildRequest &, CyShaderConverter::ShaderConverter &);
class ShaderBuildQueue {
  public:
    using Compiler = std::function<CompiledPassArtifact(const BuildRequest &)>;
    explicit ShaderBuildQueue(std::chrono::milliseconds debounce = std::chrono::milliseconds{120},
                              Compiler = {});
    ~ShaderBuildQueue();
    std::uint64_t submit(BuildRequest);
    std::optional<CompiledPassArtifact> poll();
    bool busy() const;

  private:
    void run(std::stop_token);
    mutable std::mutex mutex_;
    std::condition_variable_any cv_;
    std::optional<BuildRequest> pending_;
    std::optional<CompiledPassArtifact> completed_;
    std::chrono::steady_clock::time_point changed_;
    std::chrono::milliseconds debounce_;
    Compiler compiler_;
    std::uint64_t revision_ = 0;
    bool compiling_ = false;
    std::jthread worker_;
};
} // namespace CyShaderEditor
