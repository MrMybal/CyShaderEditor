#pragma once
#include "Project.h"
#include <CyNodalGraphShader/Generator/Generator.h>
#include <set>
#include <shared_mutex>
namespace CyShaderEditor {
CyNodalGraphShader::ShaderGraphGenerator makeGenerator();
struct GraphModule {
    std::string path;
    CyNodalGraphShader::NodeGraph graph;
};
class ProjectIncludeResolver final : public CyShaderConverter::IIncludeResolver {
  public:
    explicit ProjectIncludeResolver(fs::path root, std::vector<std::string> includePaths = {});
    void setBuffer(const fs::path &, std::string);
    void closeBuffer(const fs::path &);
    void setGraph(const fs::path &, CyNodalGraphShader::NodeGraph);
    void setLibraries(std::shared_ptr<const CyNodalGraphShader::ShaderLibraryRegistry>);
    std::optional<CyShaderConverter::IncludeResult> Resolve(std::string_view, std::string_view,
                                                            bool) const override;
    std::set<std::string> dependents(const fs::path &) const;
    void exposeFunctions(const fs::path &, std::string_view,
                         CyNodalGraphShader::ShaderLibraryRegistry &) const;
    std::shared_ptr<ProjectIncludeResolver> snapshot() const;

  private:
    std::string key(const fs::path &) const;
    fs::path root_;
    std::vector<std::string> search_;
    mutable std::shared_mutex mutex_;
    std::map<std::string, std::string> buffers_;
    std::map<std::string, CyNodalGraphShader::NodeGraph> graphs_;
    std::shared_ptr<const CyNodalGraphShader::ShaderLibraryRegistry> libraries_;
    mutable std::map<std::string, std::set<std::string>> dependencies_;
};
} // namespace CyShaderEditor
