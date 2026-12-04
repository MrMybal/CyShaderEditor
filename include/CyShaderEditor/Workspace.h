#pragma once
#include "VulkanPreviewEngine.h"
namespace CyShaderEditor {
class Workspace {
  public:
    Workspace(fs::path workspaceDirectory, fs::path slangd, VulkanPreviewEngine::Upload);
    ~Workspace();
    void openProject(const fs::path &);
    void openFile(const fs::path &);
    void draw();
    void setHelpHandler(std::function<void(std::string_view)>);
    std::string activeCode() const;
    void setActiveCode(std::string);
    std::uint64_t previewRevision() const;
    bool compilerHasErrors() const;
    bool hasPreview() const;
    std::string status() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace CyShaderEditor
