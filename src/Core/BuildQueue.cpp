#include <CyShaderEditor/BuildQueue.h>
#include <CyShaderEditor/ParameterAnnotations.h>
namespace CyShaderEditor {
CompiledPassArtifact compileShader(const BuildRequest &r, CyShaderConverter::ShaderConverter &converter) {
    using namespace CyShaderConverter;
    if (!r.passes.empty()) {
        std::vector<std::shared_ptr<const CompiledPassArtifact>> passes;
        for (auto pass : r.passes) {
            pass.revision = r.revision;
            auto result = std::make_shared<CompiledPassArtifact>(compileShader(pass, converter));
            if (!result->compiled.success)
                return *result;
            passes.push_back(std::move(result));
        }
        auto result = *passes.at(std::min(r.selectedPass, passes.size() - 1));
        result.passes = std::move(passes);
        return result;
    }
    CompiledPassArtifact a;
    a.revision = r.revision;
    a.path = r.path;
    a.source = r.source;
    a.compute = r.stage == ShaderStage::Compute;
    if (r.graph) {
        auto generator = makeGenerator();
        if (r.libraries)
            generator.libraries = *r.libraries;
        auto options = r.graphOptions;
        const bool material = options.context && options.context->name() == "Material" &&
                              options.language == CyNodalGraphShader::ShaderLanguage::Slang;
        if (material)
            options.backend.mode = CyNodalGraphShader::EmissionMode::CallableModule;
        a.graph = generator.generate(*r.graph, options);
        if (!a.graph.success) {
            for (const auto &d : a.graph.diagnostics)
                a.compiled.diagnostics.push_back({DiagnosticSeverity::Error, d.message, r.path,
                                                  static_cast<std::uint32_t>(d.line), 0,
                                                  "graph:" + std::to_string(d.node)});
            return a;
        }
        a.source = a.graph.source;
        if (material) {
            a.source += "\n[shader(\"fragment\")] float4 " + r.entry +
                        R"((float3 normal:NORMAL,float2 uv:TEXCOORD0):SV_Target {
GraphInput input=(GraphInput)0; GraphOutput m=EvalGraph(input); float3 n=normalize(normal);
float3 l=normalize(float3(-0.4,0.7,1)); float d=max(dot(n,l),0);
float spec=pow(max(dot(reflect(-l,n),float3(0,0,1)),0),2+126*(1-m.Roughness));
return float4(m.BaseColor*(0.1+d*0.8)+spec*lerp(0.04,m.BaseColor,m.Metallic)+m.Emissive,m.Opacity); }
)";
        }
    }
    ConvertOptions o;
    o.sourceLanguage = r.graph ? ShaderLanguage::Slang : languageFor(r.path);
    if (r.graph)
        o.sourceLanguage =
            r.graphOptions.language == CyNodalGraphShader::ShaderLanguage::Slang  ? ShaderLanguage::Slang
            : r.graphOptions.language == CyNodalGraphShader::ShaderLanguage::Glsl ? ShaderLanguage::Glsl
                                                                                  : ShaderLanguage::Hlsl;
    o.targetLanguage = ShaderLanguage::Spirv;
    o.stage = r.stage;
    o.entryPoint = r.entry;
    o.sourceName = r.path;
    o.emitSpirv = true;
    o.emitReflection = true;
    o.emitSpirvDisassembly = true;
    o.vulkanVersion = VulkanVersion::V1_3;
    o.includeResolver = r.resolver.get();
    o.defines = r.defines;
    const auto source = stripParameterAnnotations(a.source);
    a.compiled = converter.Convert(source, o);
    if (!a.compiled.success)
        return a;
    if (!r.vertexSource.empty()) {
        auto v = o;
        v.stage = ShaderStage::Vertex;
        v.sourceName = r.vertexPath;
        v.sourceLanguage = languageFor(r.vertexPath);
        v.entryPoint = r.vertexEntry;
        a.vertex = converter.Convert(r.vertexSource, v);
        if (!a.vertex.success) {
            a.compiled.success = false;
            a.compiled.diagnostics.insert(a.compiled.diagnostics.end(), a.vertex.diagnostics.begin(),
                                          a.vertex.diagnostics.end());
            return a;
        }
    }
    for (auto target : {ShaderLanguage::Slang, ShaderLanguage::Glsl, ShaderLanguage::Hlsl}) {
        auto t = o;
        t.targetLanguage = target;
        const auto result = converter.Convert(source, t);
        a.translations[target] = result.success
                                     ? result.targetSource
                                     : (result.diagnostics.empty() ? "Conversion unavailable"
                                                                   : result.diagnostics.front().message);
    }
    o.optimization = OptLevel::Performance;
    auto optimized = converter.Convert(source, o);
    if (optimized.success)
        a.optimizedDisassembly = optimized.spirvDisassembly;
    return a;
}
ShaderBuildQueue::ShaderBuildQueue(std::chrono::milliseconds delay, Compiler compiler)
    : debounce_(delay), compiler_(std::move(compiler)), worker_([this](std::stop_token s) { run(s); }) {}
ShaderBuildQueue::~ShaderBuildQueue() {
    worker_.request_stop();
    cv_.notify_all();
}
std::uint64_t ShaderBuildQueue::submit(BuildRequest r) {
    std::lock_guard lock(mutex_);
    r.revision = ++revision_;
    pending_ = std::move(r);
    changed_ = std::chrono::steady_clock::now();
    completed_.reset();
    cv_.notify_all();
    return revision_;
}
std::optional<CompiledPassArtifact> ShaderBuildQueue::poll() {
    std::lock_guard lock(mutex_);
    auto r = std::move(completed_);
    completed_.reset();
    return r;
}
bool ShaderBuildQueue::busy() const {
    std::lock_guard lock(mutex_);
    return compiling_ || pending_.has_value();
}
void ShaderBuildQueue::run(std::stop_token stop) {
    CyShaderConverter::ShaderConverter converter;
    while (!stop.stop_requested()) {
        BuildRequest request;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, stop, [&] { return pending_.has_value(); });
            if (stop.stop_requested())
                break;
            auto due = changed_ + debounce_;
            if (cv_.wait_until(lock, stop, due, [&] { return changed_ + debounce_ != due; }))
                continue;
            if (stop.stop_requested())
                break;
            request = std::move(*pending_);
            pending_.reset();
            compiling_ = true;
        }
        CompiledPassArtifact artifact;
        try {
            artifact = compiler_ ? compiler_(request) : compileShader(request, converter);
        } catch (const std::exception &e) {
            artifact.revision = request.revision;
            artifact.path = request.path;
            artifact.compiled.diagnostics.push_back(
                {CyShaderConverter::DiagnosticSeverity::Error, e.what(), request.path, 0, 0, "compiler"});
        }
        {
            std::lock_guard lock(mutex_);
            compiling_ = false;
            if (request.revision == revision_)
                completed_ = std::move(artifact);
        }
    }
}
} // namespace CyShaderEditor
