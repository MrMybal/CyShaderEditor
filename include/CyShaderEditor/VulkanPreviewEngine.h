#pragma once
#include "BuildQueue.h"
#include <CyNodalGraphShader/UI/PreviewRenderer.h>
#include <array>
namespace CyShaderEditor {
enum class PreviewMode { Frame2D, Mesh3D, UiFrame, ComputeLab, MultiPass };
enum class PreviewChannel { RGB, R, G, B, A, Luminance, FalseColor, NaN, Wireframe, Normals, UVs };
struct PreviewSettings {
    std::size_t inspectPass = 0;
    bool feedback = false;
    bool skybox = true;
    fs::path environment;
    PreviewChannel channel = PreviewChannel::RGB;
    int width = 512, height = 512;
    PreviewMode mode = PreviewMode::Frame2D;
    std::string mesh = "Sphere";
    double time = 0, deltaTime = 1.0 / 60.0;
    std::uint32_t frame = 0;
    std::array<float, 4> mouse{};
    cyui::OrbitCamera camera;
    std::map<std::string, CyNodalGraphShader::Value> parameters;
    std::map<std::string, fs::path> textures;
    std::array<std::uint32_t, 3> dispatch{0, 0, 1};
};
struct PixelSample {
    std::array<float, 4> rgba{};
    float luminance = 0;
    bool nan = false, infinite = false;
};
struct PreviewFrame {
    std::vector<double> passMicroseconds;
    bool validationEnabled = false;
    int width = 0, height = 0;
    std::uint64_t revision = 0, serial = 0;
    std::vector<float> rgba;
    std::vector<float> storageValues;
    double gpuMicroseconds = 0;
    std::string device;
    std::uint32_t validationErrors = 0;
    PixelSample pixel(int x, int y) const;
    std::vector<std::uint32_t> display(PreviewChannel channel = PreviewChannel::RGB,
                                       bool checker = false) const;
    void capture(const fs::path &, bool hdr = false) const;
};
// Device and resource ownership is private. Embed with an ImGui/engine texture
// upload callback.
class VulkanPreviewEngine final : public CyNodalGraphShader::UI::IPreviewRenderer {
  public:
    using Upload = std::function<ImTextureID(std::span<const std::uint32_t>, int, int)>;
    explicit VulkanPreviewEngine(bool validation = false);
    ~VulkanPreviewEngine() override;
    void submit(std::shared_ptr<const CompiledPassArtifact>);
    void configure(PreviewSettings);
    std::shared_ptr<const PreviewFrame> latest() const;
    std::string status() const;
    void setUpload(Upload);
    cyui::ImageData render(const CyNodalGraphShader::GeneratedShader &,
                           const CyNodalGraphShader::UI::PreviewRequest &) override;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
// Throws for unavailable hardware. Tests report an explicit skip only for that
// condition.
class VulkanUnavailable : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};
PreviewFrame renderOffscreen(const CompiledPassArtifact &, const PreviewSettings &, bool validation = true);
} // namespace CyShaderEditor
