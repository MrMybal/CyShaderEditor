#include <CyNodalGraphShader/Contexts/BuiltinContexts.h>
#include <CyNodalGraphShader/Serialization.h>
#include <CyShaderEditor/BuildQueue.h>
#include <CyShaderEditor/FileWatcher.h>
#include <CyShaderEditor/HybridLinker.h>
#include <CyShaderEditor/LspClient.h>
#include <CyShaderEditor/ParameterAnnotations.h>
#include <CyShaderEditor/Project.h>
#include <CyShaderEditor/VulkanPreviewEngine.h>
#include <cmath>
#include <future>
#include <iostream>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

using namespace CyShaderEditor;
namespace {
fs::path testExecutable;
void require(bool condition, std::string_view message) {
    if (!condition)
        throw std::runtime_error(std::string(message));
}
template <class F> void rejects(F &&f) {
    bool rejected = false;
    try {
        f();
    } catch (const std::exception &) {
        rejected = true;
    }
    require(rejected, "Invalid input accepted");
}
template <class F> bool waitFor(F &&predicate, std::chrono::seconds timeout = std::chrono::seconds(30)) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    do {
        if (predicate())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    } while (std::chrono::steady_clock::now() < deadline);
    return false;
}
BuildRequest requestFor(const ShaderProject &p, const fs::path &directory) {
    const auto &pass = p.passes.front();
    BuildRequest r;
    r.stage = pass.kind == "Compute" ? CyShaderConverter::ShaderStage::Compute
                                     : CyShaderConverter::ShaderStage::Fragment;
    auto path = pass.kind == "Compute" ? pass.compute : pass.fragment;
    r.path = (directory / path).generic_string();
    r.entry = pass.kind == "Compute" ? pass.entryCompute : pass.entryFragment;
    r.revision = 1;
    r.resolver = std::make_shared<ProjectIncludeResolver>(directory, p.includePaths);
    if (p.name == "NodalMaterial" || p.name == "NodalUI")
        r.graphOptions.context = CyNodalGraphShader::makeContext(
            p.name == "NodalMaterial" ? CyNodalGraphShader::BuiltinContext::Material
                                      : CyNodalGraphShader::BuiltinContext::UI);
    if (fs::path(path).extension() == ".cygraph")
        r.graph = parseGraph(readText(r.path));
    else
        r.source = readText(r.path);
    return r;
}
void printDiagnostics(const CompiledPassArtifact &a) {
    for (const auto &d : a.compiled.diagnostics)
        std::cerr << d.file << ':' << d.line << ": " << d.message << '\n';
}
void projectContract() {
    auto p = createTemplate("SlangPBR", fs::current_path() / "test-project");
    auto q = ShaderProject::parse(p.serialize());
    require(q.serialize() == p.serialize(), "Project roundtrip");
    auto json = Json::parse(p.serialize());
    json["version"] = 2;
    rejects([&] { ShaderProject::parse(json.dump()); });
    json["version"] = 1;
    json["passes"].push_back(json["passes"][0]);
    rejects([&] { ShaderProject::parse(json.dump()); });
    rejects([] { ShaderProject::parse("{broken"); });
}
void hybridContract() {
    auto directory = fs::current_path() / "test-hybrid";
    auto p = createTemplate("HybridGraphCode", directory);
    auto r = requestFor(p, directory);
    CyShaderConverter::ShaderConverter converter;
    auto module = r.resolver->Resolve("Surface.gen.slang", r.path, false);
    require(module && module->contents.find("EvalGraph") != std::string::npos,
            "Graph virtual module missing");
    auto compiled = compileShader(r, converter);
    printDiagnostics(compiled);
    require(compiled.compiled.success, "Hybrid graph include compilation");
    auto importedRequest = r;
    const auto newline = importedRequest.source.find('\n');
    importedRequest.source = "import \"Surface.gen.slang\";" + importedRequest.source.substr(newline);
    auto imported = compileShader(importedRequest, converter);
    printDiagnostics(imported);
    require(imported.compiled.success, "Slang virtual graph import compilation");
    for (const auto &extension : {std::string("hlsl"), std::string("glsl")}) {
        BuildRequest linked;
        linked.path = (directory / ("linked." + extension)).generic_string();
        linked.resolver = r.resolver;
        linked.source = extension == "glsl"
                            ? "#version 450\n#extension GL_GOOGLE_include_directive : require\n#include "
                              "\"Surface.gen.glsl\"\nlayout(location=0) out vec4 color; void "
                              "main(){GraphInput args=GraphInput(0.0); color=EvalGraph(args).OutColor;}\n"
                            : "#include \"Surface.gen.hlsl\"\nfloat4 main():SV_Target{GraphInput "
                              "input=(GraphInput)0; return EvalGraph(input).OutColor;}\n";
        auto result = compileShader(linked, converter);
        printDiagnostics(result);
        require(result.compiled.success, "Virtual graph module language compilation");
    }
    r.resolver->setBuffer("open.slang", "float helper(float x) { return x*2; }");
    auto open = r.resolver->Resolve("open.slang", r.path, false);
    require(open && open->contents.find("helper") != std::string::npos, "Unsaved include missing");
    auto snapshot = r.resolver->snapshot();
    r.resolver->setBuffer("open.slang", "new contents");
    require(snapshot->Resolve("open.slang", r.path, false)->contents == open->contents, "Snapshot isolation");
    CyNodalGraphShader::ShaderLibraryRegistry library;
    r.resolver->exposeFunctions("open.slang", open->contents, library);
    require(library.find("open.slang:helper") != nullptr, "Code function exposure");
    auto libraries = std::make_shared<CyNodalGraphShader::ShaderLibraryRegistry>(library);
    CyNodalGraphShader::NodeRegistry palette;
    libraries->expose(palette);
    CyNodalGraphShader::NodeGraph codeGraph;
    auto argument = codeGraph.constant(CyNodalGraphShader::Value(0.25));
    auto function = palette.instantiate(codeGraph, "open.slang:helper");
    std::string connectionError;
    require(codeGraph.connect(argument, function, 0, connectionError), "Library function connection");
    codeGraph.outputs["OutColor"] = function;
    BuildRequest libraryRequest;
    libraryRequest.path = "library.cygraph";
    libraryRequest.graph = codeGraph;
    libraryRequest.libraries = libraries;
    libraryRequest.resolver = snapshot;
    auto libraryShader = compileShader(libraryRequest, converter);
    printDiagnostics(libraryShader);
    require(libraryShader.compiled.success, "Code function to graph compilation");
    auto graph = parseGraph(readText(directory / "Surface.cygraph"));
    auto id = graph.constant(CyNodalGraphShader::Value{0.1, 0.2, 0.3, 1}, CyNodalGraphShader::Float(4));
    graph.outputs["OutColor"] = id;
    r.resolver->setGraph("Surface.cygraph", graph);
    const auto changed = r.resolver->Resolve("Surface.gen.slang", r.path, false);
    require(changed->contents != module->contents, "Live graph invalidation");
    auto rebuilt = compileShader(r, converter);
    printDiagnostics(rebuilt);
    require(rebuilt.compiled.success && rebuilt.compiled.spirv != compiled.compiled.spirv,
            "Hybrid dependent did not rebuild");
}
void annotationsContract() {
    auto annotations =
        parseParameterAnnotations("[Range(0.1,4.0)]\nfloat uExposure;\nfloat3 uTint; [Color]\nfloat speed; "
                                  "// @range(-1, 2) @step(0.01)\n");
    require(annotations.at("uExposure").minimum == 0.1f, "Range attribute");
    require(annotations.at("uTint").color, "Color annotation");
    require(annotations.at("speed").step == 0.01f, "Step annotation");
    require(isBuiltin("iTime") && !isBuiltin("uExposure"), "Builtin classification");
    auto text = stripParameterAnnotations("[Range(0,1)] float value;\n[Color] float3 tint;\n");
    require(text.find("Range") == std::string::npos && std::count(text.begin(), text.end(), '\n') == 2,
            "Annotation stripping");
    rejects([] { parseParameterAnnotations("float x; // @range(2,1)"); });
}
void queueContract() {
    std::atomic<int> calls = 0;
    ShaderBuildQueue queue(std::chrono::milliseconds(30), [&](const BuildRequest &r) {
        ++calls;
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        if (r.source == "throw")
            throw std::runtime_error("Expected compile exception");
        CompiledPassArtifact a;
        a.revision = r.revision;
        a.source = r.source;
        a.compiled.success = true;
        return a;
    });
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; ++i) {
        BuildRequest r;
        r.source = std::to_string(i);
        queue.submit(std::move(r));
    }
    require(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(50), "submit blocked UI");
    std::optional<CompiledPassArtifact> result;
    require(waitFor([&] {
                result = queue.poll();
                return result.has_value();
            }),
            "Build timeout");
    require(result->source == "19" && calls == 1, "Debounce/latest revision failure");
    BuildRequest old;
    old.source = "old";
    queue.submit(old);
    std::this_thread::sleep_for(std::chrono::milliseconds(45));
    BuildRequest fresh;
    fresh.source = "fresh";
    queue.submit(fresh);
    require(waitFor([&] {
                result = queue.poll();
                return result.has_value();
            }),
            "Latest build timeout");
    require(result->source == "fresh", "Stale result escaped");
    BuildRequest bad;
    bad.source = "throw";
    queue.submit(bad);
    require(waitFor([&] {
                result = queue.poll();
                return result.has_value();
            }),
            "Exception killed worker");
    require(!result->compiled.success && !result->compiled.diagnostics.empty(),
            "Worker exception not reported");
}
void framingContract() {
    const std::string body = R"({"jsonrpc":"2.0","method":"é漢"})";
    auto frame = JsonRpcFramer::frame(body);
    JsonRpcFramer framer;
    std::vector<std::string> messages;
    for (char c : frame) {
        auto next = framer.feed({&c, 1});
        messages.insert(messages.end(), next.begin(), next.end());
    }
    require(messages == std::vector<std::string>{body}, "Fragmented UTF8 framing");
    require(framer.feed(frame + frame).size() == 2, "Coalesced framing");
    rejects([] {
        JsonRpcFramer f;
        f.feed("Content-Length: -1\r\n\r\n");
    });
    rejects([] {
        JsonRpcFramer f;
        f.feed("Content-Length: 1\r\nContent-Length: 1\r\n\r\nx");
    });
    rejects([] {
        JsonRpcFramer f;
        f.feed("Content-Length: 999999999\r\n\r\n");
    });
    const auto path = fs::current_path() / "Space é/shader.slang";
    require(uriFile(fileUri(path)) == path, "File URI roundtrip");
}
void lspContract() {
    LspClient missing;
    require(!missing.start("not-a-slangd-executable", fs::current_path()), "Missing LSP fallback");
    require(!LspClient::builtinCompletions().empty(), "Missing builtin fallback");
    LspClient client;
    require(client.start(EDITOR_SLANGD, fs::current_path()), "Local slangd did not start");
    require(waitFor([&] { return client.ready(); }), "slangd initialize timeout");
    auto path = fs::current_path() / "lsp-test.slang";
    client.open(path, "[shader(\"fragment\")] float4 main() : SV_Target { return "
                      "float4(1,0,0,1); }\n");
    auto id = client.request("textDocument/hover", {{"textDocument", {{"uri", fileUri(path)}}},
                                                    {"position", {{"line", 0}, {"character", 29}}}});
    bool response = false;
    require(waitFor([&] {
                for (const auto &message : client.poll())
                    if (message.contains("id") && message["id"] == id)
                        response = true;
                return response;
            }),
            "slangd hover RPC timeout");
    client.change(path, "this is not valid shader code", 2);
    bool diagnostic = false;
    require(waitFor([&] {
                for (const auto &message : client.poll())
                    if (message.value("method", std::string{}) == "textDocument/publishDiagnostics" &&
                        !message["params"]["diagnostics"].empty())
                        diagnostic = true;
                return diagnostic;
            }),
            "Live LSP diagnostics timeout");
    client.close(path);
    client.stop();
    require(!client.available(), "slangd process did not stop");
}
void lspNonblockingContract() {
    auto fake = testExecutable.parent_path() / ("editor_fake_lsp" + testExecutable.extension().string());
    fs::copy_file(testExecutable, fake, fs::copy_options::overwrite_existing);
    LspClient client;
    require(client.start(fake, fs::current_path()), "Fake LSP launch");
    require(waitFor([&] { return client.ready(); }), "Fake LSP initialization");
    const std::string source(1024 * 1024, 'x');
    const auto start = std::chrono::steady_clock::now();
    for (int version = 1; version <= 4; ++version)
        client.change(fs::current_path() / "large.slang", source, version);
    require(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(500),
            "Blocked LSP server froze the caller");
    const auto shutdown = std::chrono::steady_clock::now();
    client.stop();
    require(std::chrono::steady_clock::now() - shutdown < std::chrono::seconds(2),
            "Blocked LSP shutdown did not finish");
    std::error_code ec;
    fs::remove(fake, ec);
}
void watcherContract() {
    auto path = fs::current_path() / "watch-test.slang";
    writeText(path, "one");
    FileWatcher watcher;
    watcher.watch(path);
    require(watcher.poll().empty(), "False watcher change");
    auto previous = fs::last_write_time(path);
    writeText(path, "two");
    fs::last_write_time(path, previous + std::chrono::seconds(2));
    require(watcher.poll() == std::vector<fs::path>{path}, "External change not found");
    fs::remove(path);
    require(watcher.poll().size() == 1, "Deletion not found");
}
void regression(std::string_view name) {
    auto directory = fs::current_path() / "regression" / name;
    auto p = createTemplate(name, directory);
    CyShaderConverter::ShaderConverter converter;
    auto a = compileShader(requestFor(p, directory), converter);
    printDiagnostics(a);
    require(a.compiled.success, "Template compile failed");
    require(a.compiled.spirv.size() > 5 && a.compiled.spirv[0] == 0x07230203, "Invalid SPIR-V");
    require(!a.compiled.reflection.entryPoints.empty(), "Missing reflection");
    require(!a.compiled.reflection.resources.empty(), "Missing resource reflection");
    require(!a.compiled.spirvDisassembly.empty(), "Missing disassembly");
    require(a.translations.size() == 3, "Missing cross compiler output");
    for (const auto &[language, source] : a.translations) {
        CyShaderConverter::ConvertOptions options;
        options.sourceLanguage = language;
        options.targetLanguage = CyShaderConverter::ShaderLanguage::Spirv;
        options.emitSpirv = true;
        options.stage =
            a.compute ? CyShaderConverter::ShaderStage::Compute : CyShaderConverter::ShaderStage::Fragment;
        auto recompiled = converter.Convert(source, options);
        if (!recompiled.success)
            for (const auto &diagnostic : recompiled.diagnostics)
                std::cerr << diagnostic.message << '\n';
        require(recompiled.success, "Cross compiler output did not recompile");
        std::string mismatch;
        require(a.compiled.reflection.InterfaceEquivalent(recompiled.reflection, &mismatch), mismatch);
    }
    writeText(directory / "reflection.json", a.compiled.reflection.ToJson());
}
void vulkanSmoke() {
    auto directory = fs::current_path() / "vulkan-smoke";
    auto p = createTemplate("GLSLShadertoy", directory);
    auto request = requestFor(p, directory);
    request.source = R"(#version 450
layout(set=1,binding=3) uniform Parameters { float uExposure; vec4 uTint; } params;
layout(push_constant) uniform Push { float uTime; } pc;
layout(location=0) out vec4 color;
void main() { color=vec4(params.uTint.rgb*params.uExposure+pc.uTime,1); }
)";
    CyShaderConverter::ShaderConverter converter;
    auto a = compileShader(request, converter);
    printDiagnostics(a);
    require(a.compiled.success, "Smoke shader compile");
    PreviewSettings s;
    s.width = 32;
    s.height = 24;
    s.time = 0.25;
    s.parameters["uExposure"] = CyNodalGraphShader::Value(2);
    s.parameters["uTint"] = CyNodalGraphShader::Value{0.1, 0.2, 0.3, 1};
    auto image = renderOffscreen(a, s, true);
    auto pixel = image.pixel(16, 12);
    require(std::abs(pixel.rgba[0] - 0.45f) < 0.0001f && std::abs(pixel.rgba[1] - 0.65f) < 0.0001f,
            "Reflected UBO/pushconstant readback incorrect");
    require(image.validationErrors == 0, "Vulkan validation errors");
    require(image.validationEnabled, "Vulkan validation layer was not enabled");
    require(image.gpuMicroseconds >= 0, "GPU timestamps missing");
    image.capture(directory / "offscreen.png");
    auto computeProject = createTemplate("HLSLCompute", directory / "compute");
    auto compute = compileShader(requestFor(computeProject, directory / "compute"), converter);
    printDiagnostics(compute);
    require(compute.compiled.success, "Compute compile");
    auto computed = renderOffscreen(compute, s, true);
    require(computed.validationErrors == 0, "Compute validation errors");
    require(!computed.storageValues.empty(), "Storage buffer readback missing");
    auto c = computed.pixel(0, 0);
    require(std::abs(c.rgba[0] - 1.0f / 32) < 0.0001f, "RWTexture2D dispatch readback");
    auto material = createTemplate("SlangPBR", directory / "mesh");
    auto mesh = compileShader(requestFor(material, directory / "mesh"), converter);
    printDiagnostics(mesh);
    require(mesh.compiled.success, "Mesh compile");
    s.mode = PreviewMode::Mesh3D;
    auto meshImage = renderOffscreen(mesh, s, true);
    require(meshImage.validationErrors == 0, "Mesh validation errors");
    s.channel = PreviewChannel::Normals;
    auto normalImage = renderOffscreen(mesh, s, true);
    require(normalImage.validationErrors == 0 && normalImage.pixel(16, 12).rgba[2] > 0.5f,
            "Normals debug adapter");
    s.channel = PreviewChannel::RGB;
    BuildRequest second;
    second.path = "post.glsl";
    second.source = R"(#version 450
layout(set=0,binding=0) uniform sampler2D previous;
layout(location=0) out vec4 color;
void main(){color=texelFetch(previous,ivec2(gl_FragCoord.xy),0)*2;}
)";
    BuildRequest multi;
    multi.passes = {request, second};
    multi.selectedPass = 1;
    auto chain = compileShader(multi, converter);
    printDiagnostics(chain);
    require(chain.compiled.success, "Multipass compilation");
    s.mode = PreviewMode::MultiPass;
    s.inspectPass = 1;
    auto chained = renderOffscreen(chain, s, true);
    require(chained.validationErrors == 0 && chained.passMicroseconds.size() == 2,
            "Multipass Vulkan validation/timestamps");
    require(std::abs(chained.pixel(16, 12).rgba[0] - 0.9f) < 0.0001f, "Multipass texture routing");
    CyNodalGraphShader::NodeGraph preshaderGraph;
    auto clock = preshaderGraph.uniform("uTime");
    auto sine = preshaderGraph.add(CyNodalGraphShader::Op::Sin, CyNodalGraphShader::Float(), {clock});
    preshaderGraph.outputs["OutColor"] = sine;
    BuildRequest preshaderRequest;
    preshaderRequest.path = "preshader.cygraph";
    preshaderRequest.graph = preshaderGraph;
    auto preshaderArtifact = compileShader(preshaderRequest, converter);
    printDiagnostics(preshaderArtifact);
    require(preshaderArtifact.compiled.success && !preshaderArtifact.graph.preshader.outputs.empty(),
            "Preshader extraction");
    s.mode = PreviewMode::Frame2D;
    auto preshaderFrame = renderOffscreen(preshaderArtifact, s, true);
    require(preshaderFrame.validationErrors == 0 &&
                std::abs(preshaderFrame.pixel(0, 0).rgba[0] - std::sin(0.25f)) < 0.00001f,
            "Preshader CPU to GPU packing");
    s.mode = PreviewMode::Frame2D;
    VulkanPreviewEngine engine(true);
    engine.configure(s);
    engine.submit(std::make_shared<CompiledPassArtifact>(a));
    require(waitFor([&] { return static_cast<bool>(engine.latest()); }), "Async preview timeout");
    auto revision = engine.latest()->revision;
    auto bad = a;
    bad.revision = 2;
    bad.compiled.success = false;
    engine.submit(std::make_shared<CompiledPassArtifact>(bad));
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    require(engine.latest()->revision == revision, "Invalid shader replaced last valid pipeline");
    require(engine.latest()->validationErrors == 0, "Async Vulkan validation errors");
    BuildRequest feedback;
    feedback.path = "feedback.glsl";
    feedback.source = R"(#version 450
layout(set=0,binding=0) uniform sampler2D iChannel0;
layout(location=0) out vec4 color;
void main(){color=texelFetch(iChannel0,ivec2(gl_FragCoord.xy),0)+vec4(0.1,0,0,1);}
)";
    auto feedbackArtifact = compileShader(feedback, converter);
    require(feedbackArtifact.compiled.success, "Feedback compile");
    feedbackArtifact.revision = 3;
    s.feedback = true;
    engine.configure(s);
    engine.submit(std::make_shared<CompiledPassArtifact>(feedbackArtifact));
    require(waitFor([&] {
                return engine.latest()->revision == 3 && engine.latest()->pixel(0, 0).rgba[0] > 0.25f;
            }),
            "Previous frame feedback did not accumulate");
    require(engine.latest()->validationErrors == 0, "Feedback Vulkan validation");
    PreviewFrame nonfinite;
    nonfinite.width = 1;
    nonfinite.height = 1;
    nonfinite.rgba = {std::numeric_limits<float>::quiet_NaN(), 0, 0, 1};
    require(nonfinite.pixel(0, 0).nan && nonfinite.display()[0] == 0xffff00ff, "NaN pixel inspection");
    std::cout << image.device << " GPU " << image.gpuMicroseconds
              << " us; Validation errors: " << image.validationErrors << '\n';
}
} // namespace
int main(int argc, char **argv) {
    try {
        testExecutable = fs::absolute(argv[0]);
        if (testExecutable.stem() == "editor_fake_lsp") {
#ifdef _WIN32
            _setmode(_fileno(stdout), _O_BINARY);
#endif
            std::cout << JsonRpcFramer::frame(R"({"jsonrpc":"2.0","id":1,"result":{"capabilities":{}}})")
                      << std::flush;
            std::this_thread::sleep_for(std::chrono::seconds(60));
            return 0;
        }
        require(argc >= 2, "Missing test name");
        const std::string name = argv[1];
        if (name == "Project")
            projectContract();
        else if (name == "HybridLinker")
            hybridContract();
        else if (name == "ParameterAnnotations")
            annotationsContract();
        else if (name == "BuildQueue")
            queueContract();
        else if (name == "LspFraming")
            framingContract();
        else if (name == "LspProcess")
            lspContract();
        else if (name == "LspNonblocking")
            lspNonblockingContract();
        else if (name == "FileWatcher")
            watcherContract();
        else if (name == "Regression") {
            require(argc >= 3, "Missing template");
            regression(argv[2]);
        } else if (name == "VulkanSmoke")
            vulkanSmoke();
        else
            throw std::runtime_error("Unknown test");
        std::cout << name << ": PASS\n";
        return 0;
    } catch (const VulkanUnavailable &e) {
        std::cout << "SKIP: " << e.what() << '\n';
        return 77;
    } catch (const std::exception &e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
