#include <CyNodalGraphShader/Contexts/BuiltinContexts.h>
#include <CyNodalGraphShader/Serialization.h>
#include <CyNodalGraphShader/Specs/LwcSpec.h>
#include <CyNodalGraphShader/UI/Panels.h>
#include <CyShaderEditor/FileWatcher.h>
#include <CyShaderEditor/LspClient.h>
#include <CyShaderEditor/ParameterAnnotations.h>
#include <CyShaderEditor/Workspace.h>
#include <TextEditor.h>
#include <cmath>
#include <cstring>
#include <cyui/modules/DataGrid.h>
#include <cyui/modules/FilePicker.h>
#include <cyui/modules/Hierarchy.h>
#include <cyui/modules/Plots.h>
#include <imgui_internal.h>

namespace CyShaderEditor {
struct Workspace::Impl {
    struct Document {
        fs::path path;
        std::unique_ptr<cyui::CodeEditor> editor;
        bool dirty = false;
        int version = 1;
        TextEditor::AutoCompleteConfig completion;
    };
    fs::path root, projectPath, slangd, templatesRoot;
    ShaderProject project;
    std::vector<std::unique_ptr<Document>> documents;
    int activeDocument = 0, activePass = 0, preset = 2, context = 0;
    int graphFitFrames = 0;
    std::string graphPath, error, hoverText;
    std::unique_ptr<CyNodalGraphShader::UI::EditorSession> graph;
    std::shared_ptr<ProjectIncludeResolver> resolver;
    ShaderBuildQueue builds;
    VulkanPreviewEngine engine;
    LspClient lsp;
    FileWatcher watcher;
    PreviewSettings preview;
    VulkanPreviewEngine::Upload upload;
    std::function<void(std::string_view)> help;
    std::shared_ptr<const CompiledPassArtifact> artifact;
    std::map<std::uint64_t, std::pair<std::string, Document *>> lspRequests;
    std::vector<CyShaderConverter::Diagnostic> compilerDiagnostics, lspDiagnostics;
    std::map<std::string, ParameterAnnotation> annotations;
    cyui::CodeEditor generated, translated, disassembly;
    cyui::DiffDocument diff;
    cyui::DiffState diffState;
    cyui::CommandState commandState;
    cyui::HierarchyState hierarchyState;
    cyui::ViewportState viewport;
    cyui::GridModel grid{16, 4};
    cyui::GridState gridState;
    cyui::PlotState plotState;
    std::vector<cyui::Point> timings;
    std::uint64_t graphRevision = 0, lastFrameSerial = 0;
    int targetLanguage = 0, channel = 0;
    bool commandsOpen = false, layoutDirty = true, playing = true, step = false, openDialog = false;
    float speed = 1;
    double time = 0;
    std::uint32_t frameNumber = 0;
    char openPath[1024]{};
    char meshImport[1024]{}, environmentImport[1024]{};
    bool selectDocument = false;
    std::uint64_t hierarchySelection = 0;
    cyui::FilePickerState picker;
    std::chrono::steady_clock::time_point lastTick = std::chrono::steady_clock::now(), lastWatch = lastTick;
    explicit Impl(fs::path directory, fs::path server, VulkanPreviewEngine::Upload cb)
        : root(std::move(directory)), slangd(std::move(server)), templatesRoot(root), engine(false),
          upload(std::move(cb)) {
        generated.setReadOnly(true);
        generated.setLanguage(cyui::CodeLanguage::hlsl);
        translated.setReadOnly(true);
        disassembly.setReadOnly(true);
    }
    Document *active() {
        return activeDocument >= 0 && static_cast<std::size_t>(activeDocument) < documents.size()
                   ? documents[static_cast<std::size_t>(activeDocument)].get()
                   : nullptr;
    }
    Json position(Document &doc, TextEditor::DocPos pos) {
        return {{"textDocument", {{"uri", fileUri(doc.path)}}},
                {"position", {{"line", pos.line}, {"character", pos.index}}}};
    }
    void openFile(const fs::path &requested) {
        try {
            openFileImpl(requested);
        } catch (const std::exception &e) {
            error = e.what();
        }
    }
    void openFileImpl(const fs::path &requested) {
        auto path = fs::absolute(requested).lexically_normal();
        if (path.extension() == ".cyshaderproj") {
            openProject(path);
            return;
        }
        if (path.extension() == ".cygraph") {
            graphPath = fs::relative(path, root).generic_string();
            graph = std::make_unique<CyNodalGraphShader::UI::EditorSession>();
            graph->graph = parseGraph(readText(path));
            graphFitFrames = 3;
            if (!graph->graph.nodes.empty())
                graph->canvas.reveal = graph->graph.nodes.begin()->first;
            graph->generator = makeGenerator();
            if (project.name == "NodalMaterial" || project.name == "NodalUI") {
                context = project.name == "NodalMaterial" ? 0 : 2;
                graph->options.context =
                    CyNodalGraphShader::makeContext(static_cast<CyNodalGraphShader::BuiltinContext>(context));
            }
            CyNodalGraphShader::registerStandardLibrary(graph->palette);
            graph->options.specs.push_back(std::make_shared<CyNodalGraphShader::LwcSpec>());
            graph->generator.conversions.add(std::make_shared<CyNodalGraphShader::LwcConversionRule>());
            if (project.name == "HybridGraphCode") {
                context = 1;
                graph->options.context =
                    CyNodalGraphShader::makeContext(CyNodalGraphShader::BuiltinContext::PostProcess);
            }
            graphRevision = 0;
            resolver->setGraph(graphPath, graph->graph);
            watcher.watch(path);
            return;
        }
        for (std::size_t i = 0; i < documents.size(); ++i)
            if (documents[i]->path == path) {
                activeDocument = static_cast<int>(i);
                selectDocument = true;
                return;
            }
        auto doc = std::make_unique<Document>();
        doc->path = path;
        doc->editor = std::make_unique<cyui::CodeEditor>();
        doc->editor->setLanguageForPath(path.string());
        if (path.extension() == ".slang")
            doc->editor->setLanguage(cyui::CodeLanguage::hlsl);
        doc->editor->native().SetShowWhitespacesEnabled(false);
        doc->editor->setText(readText(path));
        auto *d = doc.get();
        d->completion.callback = [this, d](TextEditor::AutoCompleteState &state) {
            state.suggestions = LspClient::builtinCompletions();
            if (lsp.ready() && d->path.extension() != ".glsl") {
                auto id = lsp.request("textDocument/completion", position(*d, state.searchTermEnd));
                lspRequests[id] = {"completion", d};
                state.suggestionsPromise = true;
            }
        };
        d->editor->native().SetAutoCompleteConfig(&d->completion);
        d->editor->native().SetTextHoverCallback([this, d](TextEditor::PopupData &data) {
            if (lsp.ready() && d->path.extension() != ".glsl") {
                auto id = lsp.request("textDocument/hover", position(*d, data.pos));
                lspRequests[id] = {"hover", d};
            }
            if (!hoverText.empty())
                ImGui::TextUnformatted(hoverText.c_str());
        });
        if (path.extension() != ".glsl")
            lsp.open(path, d->editor->text());
        resolver->setBuffer(path, d->editor->text());
        watcher.watch(path);
        activeDocument = static_cast<int>(documents.size());
        selectDocument = true;
        documents.push_back(std::move(doc));
    }
    void openProject(const fs::path &path) {
        try {
            openProjectImpl(path);
        } catch (const std::exception &e) {
            error = e.what();
        }
    }
    void openProjectImpl(const fs::path &path) {
        auto candidate = ShaderProject::load(path);
        for (auto &d : documents)
            lsp.close(d->path);
        documents.clear();
        graph.reset();
        graphPath.clear();
        artifact.reset();
        compilerDiagnostics.clear();
        lspDiagnostics.clear();
        lspRequests.clear();
        project = std::move(candidate);
        preset = project.graphs.empty() ? 0 : project.name == "HybridGraphCode" ? 2 : 1;
        layoutDirty = true;
        hierarchySelection = 0;
        projectPath = fs::absolute(path);
        root = projectPath.parent_path();
        resolver = std::make_shared<ProjectIncludeResolver>(root, project.includePaths);
        watcher = FileWatcher{};
        watcher.watch(projectPath);
        activePass = 0;
        lsp.start(slangd, root);
        preview = PreviewSettings{};
        preview.mode = project.previewMode == "Mesh3D"       ? PreviewMode::Mesh3D
                       : project.previewMode == "UiFrame"    ? PreviewMode::UiFrame
                       : project.previewMode == "ComputeLab" ? PreviewMode::ComputeLab
                       : project.previewMode == "MultiPass"  ? PreviewMode::MultiPass
                                                             : PreviewMode::Frame2D;
        for (auto it = project.parameters.begin(); it != project.parameters.end(); ++it) {
            CyNodalGraphShader::Value value;
            if (it.value().is_array()) {
                value.size = static_cast<std::uint8_t>(std::min<std::size_t>(16, it.value().size()));
                for (std::size_t i = 0; i < value.size; ++i)
                    value.data[i] = it.value()[i].get<double>();
            } else if (it.value().is_number())
                value.data[0] = it.value().get<double>();
            preview.parameters[it.key()] = value;
        }
        for (auto it = project.textures.begin(); it != project.textures.end(); ++it)
            preview.textures[it.key()] = root / it.value().get<std::string>();
        for (const auto &g : project.graphs)
            openFile(root / g);
        for (const auto &p : project.passes) {
            if (!p.vertex.empty())
                openFile(root / p.vertex);
            const auto source = p.kind == "Compute" ? p.compute : p.fragment;
            if (!source.empty())
                openFile(root / source);
        }
        std::error_code scanError;
        for (const auto &entry : fs::recursive_directory_iterator(
                 root, fs::directory_options::skip_permission_denied, scanError)) {
            const auto extension = entry.path().extension();
            if (entry.is_regular_file() && (extension == ".slang" || extension == ".hlsl" ||
                                            extension == ".glsl" || extension == ".cygraph"))
                watcher.watch(entry.path());
        }
        queueBuild();
    }
    std::string sourceFor(const fs::path &p) {
        auto abs = (p.is_absolute() ? p : root / p).lexically_normal();
        for (const auto &doc : documents)
            if (doc->path == abs)
                return doc->editor->text();
        return readText(abs);
    }
    void queueBuild() {
        try {
            queueBuildImpl();
        } catch (const std::exception &e) {
            error = e.what();
        }
    }
    void queueBuildImpl() {
        if (project.passes.empty())
            return;
        auto libraries = std::make_shared<CyNodalGraphShader::ShaderLibraryRegistry>();
        for (const auto &doc : documents)
            resolver->exposeFunctions(fs::relative(doc->path, root), doc->editor->text(), *libraries);
        resolver->setLibraries(libraries);
        if (graph) {
            graph->generator.libraries = *libraries;
            CyNodalGraphShader::NodeRegistry palette;
            CyNodalGraphShader::registerStandardLibrary(palette);
            libraries->expose(palette);
            graph->palette = std::move(palette);
        }
        auto makeRequest = [&](const PassDesc &pass) {
            BuildRequest r;
            r.libraries = libraries;
            r.stage = pass.kind == "Compute" ? CyShaderConverter::ShaderStage::Compute
                                             : CyShaderConverter::ShaderStage::Fragment;
            auto path = pass.kind == "Compute" ? pass.compute : pass.fragment;
            r.path = (root / path).generic_string();
            r.entry = pass.kind == "Compute" ? pass.entryCompute : pass.entryFragment;
            if (fs::path(path).extension() == ".cygraph") {
                if (graph && path == graphPath) {
                    r.graph = graph->graph;
                    r.graphOptions = graph->options;
                } else
                    r.graph = parseGraph(readText(root / path));
                r.graphOptions.backend.stage = pass.kind == "Compute"
                                                   ? CyNodalGraphShader::ShaderStage::Compute
                                                   : CyNodalGraphShader::ShaderStage::Fragment;
            } else
                r.source = sourceFor(path);
            if (!pass.vertex.empty()) {
                r.vertexPath = (root / pass.vertex).generic_string();
                r.vertexSource = sourceFor(pass.vertex);
                r.vertexEntry = pass.entryVertex;
            }
            r.resolver = resolver->snapshot();
            r.defines = project.defines;
            return r;
        };
        auto r = makeRequest(project.passes[static_cast<std::size_t>(activePass)]);
        preview.inspectPass = static_cast<std::size_t>(activePass);
        if (preview.mode == PreviewMode::MultiPass) {
            for (const auto &pass : project.passes)
                r.passes.push_back(makeRequest(pass));
            r.selectedPass = static_cast<std::size_t>(activePass);
        }
        builds.submit(std::move(r));
    }
    void save() {
        try {
            saveImpl();
        } catch (const std::exception &e) {
            error = e.what();
        }
    }
    void saveImpl() {
        for (auto &d : documents)
            if (d->dirty) {
                writeText(d->path, d->editor->text());
                d->dirty = false;
            }
        if (graph && !graphPath.empty())
            writeText(root / graphPath, CyNodalGraphShader::serialize(graph->graph));
        for (const auto &[name, value] : preview.parameters) {
            if (value.size == 1)
                project.parameters[name] = value.data[0];
            else {
                auto values = Json::array();
                for (std::size_t i = 0; i < value.size; ++i)
                    values.push_back(value.data[i]);
                project.parameters[name] = std::move(values);
            }
        }
        project.save(projectPath);
    }
    void navigate(const CyShaderConverter::Diagnostic &d) {
        if (d.stageTag.starts_with("graph:") && graph) {
            const auto node = std::stoull(d.stageTag.substr(6));
            if (node)
                graph->canvas.reveal = node;
            ImGui::SetWindowFocus("Graph Studio");
        } else if (!d.file.empty() && fs::is_regular_file(d.file)) {
            openFile(d.file);
            if (auto *doc = active())
                doc->editor->native().SetCursor({d.line ? d.line - 1 : 0, d.column ? d.column - 1 : 0});
            ImGui::SetWindowFocus("Code");
        }
    }
    void processLsp() {
        for (const auto &message : lsp.poll()) {
            if (message.value("method", std::string{}) == "textDocument/publishDiagnostics") {
                const auto &p = message["params"];
                auto path = uriFile(p["uri"].get<std::string>()).string();
                std::erase_if(lspDiagnostics, [&](const auto &d) { return d.file == path; });
                for (const auto &d : p["diagnostics"]) {
                    auto pos = d["range"]["start"];
                    lspDiagnostics.push_back(
                        {d.value("severity", 1) == 1 ? CyShaderConverter::DiagnosticSeverity::Error
                                                     : CyShaderConverter::DiagnosticSeverity::Warning,
                         d["message"].get<std::string>(), path, pos["line"].get<std::uint32_t>() + 1,
                         pos["character"].get<std::uint32_t>() + 1, "slangd"});
                }
            } else if (message.contains("id") && message["id"].is_number_unsigned()) {
                const auto id = message["id"].get<std::uint64_t>();
                auto found = lspRequests.find(id);
                if (found == lspRequests.end())
                    continue;
                auto [method, doc] = found->second;
                lspRequests.erase(found);
                if (!message.contains("result") || message["result"].is_null())
                    continue;
                const auto &result = message["result"];
                if (method == "completion") {
                    const auto &items = result.is_array() ? result : result.value("items", Json::array());
                    std::vector<std::string> suggestions;
                    for (const auto &item : items)
                        suggestions.push_back(item.value("insertText", item.value("label", std::string{})));
                    doc->editor->native().SetAutoCompleteSuggestions(suggestions);
                } else if (method == "hover" || method == "signature") {
                    auto contents = method == "hover" ? result.value("contents", Json{})
                                                      : result.value("signatures", Json{});
                    hoverText = contents.is_string()   ? contents.get<std::string>()
                                : contents.is_object() ? contents.value("value", contents.dump())
                                                       : contents.dump();
                } else if (method == "definition") {
                    auto location = result.is_array() ? (result.empty() ? Json{} : result[0]) : result;
                    if (location.is_object()) {
                        auto uri = location.value("uri", location.value("targetUri", std::string{}));
                        auto range =
                            location.contains("range") ? location["range"] : location["targetSelectionRange"];
                        if (!uri.empty()) {
                            openFile(uriFile(uri));
                            active()->editor->native().SetCursor(
                                {range["start"]["line"].get<std::size_t>(),
                                 range["start"]["character"].get<std::size_t>()});
                        }
                    }
                }
            }
        }
    }
    void tick() {
        auto now = std::chrono::steady_clock::now();
        const double delta = std::min(std::chrono::duration<double>(now - lastTick).count(), 0.1);
        lastTick = now;
        if (playing || step) {
            preview.deltaTime = step ? 1.0 / 60 : delta * speed;
            time += preview.deltaTime;
            ++frameNumber;
            step = false;
        }
        preview.time = time;
        preview.frame = frameNumber;
        preview.camera = viewport.camera;
        if (graph && graph->revision() != graphRevision) {
            graphRevision = graph->revision();
            resolver->setGraph(graphPath, graph->graph);
            queueBuild();
        }
        if (now - lastWatch > std::chrono::milliseconds(300)) {
            lastWatch = now;
            for (const auto &path : watcher.poll()) {
                if (path == projectPath) {
                    auto updated = ShaderProject::load(projectPath);
                    project.defines = std::move(updated.defines);
                    project.passes = std::move(updated.passes);
                    activePass = std::min(activePass, static_cast<int>(project.passes.size() - 1));
                    queueBuild();
                    continue;
                }
                if (path.extension() == ".cygraph") {
                    if (graph && root / graphPath == path) {
                        graph->graph = parseGraph(readText(path));
                        graph->markDirty();
                        resolver->setGraph(graphPath, graph->graph);
                    }
                } else
                    for (auto &doc : documents)
                        if (doc->path == path && !doc->dirty && fs::is_regular_file(path)) {
                            doc->editor->setText(readText(path));
                            resolver->setBuffer(path, doc->editor->text());
                            lsp.change(path, doc->editor->text(), ++doc->version);
                        }
                queueBuild();
            }
        }
        if (auto completed = builds.poll()) {
            compilerDiagnostics = completed->compiled.diagnostics;
            if (completed->compiled.success) {
                artifact = std::make_shared<CompiledPassArtifact>(std::move(*completed));
                annotations = parseParameterAnnotations(artifact->source);
                generated.setText(artifact->source);
                disassembly.setText(artifact->compiled.spirvDisassembly);
                auto language = static_cast<CyShaderConverter::ShaderLanguage>(targetLanguage + 1);
                translated.setText(artifact->translations.at(language));
                diff.setTexts(artifact->compiled.spirvDisassembly, artifact->optimizedDisassembly);
                if (graph)
                    graph->generated = artifact->graph;
                engine.submit(artifact);
            }
        }
        processLsp();
        engine.configure(preview);
    }
    void dock() {
        const auto id = ImGui::GetID("CyShaderEditorDock");
        ImGui::DockSpaceOverViewport(id, ImGui::GetMainViewport());
        if (!layoutDirty)
            return;
        layoutDirty = false;
        ImGui::DockBuilderRemoveNode(id);
        ImGui::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(id, ImGui::GetMainViewport()->WorkSize);
        ImGuiID center = id;
        auto left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.17f, nullptr, &center);
        auto right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.39f, nullptr, &center);
        auto bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.27f, nullptr, &center);
        auto params = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.40f, nullptr, &right);
        ImGui::DockBuilderDockWindow("Project", left);
        ImGui::DockBuilderDockWindow("Preview & GPU Debug", right);
        ImGui::DockBuilderDockWindow("Parameters", params);
        ImGui::DockBuilderDockWindow("Diagnostics", bottom);
        ImGui::DockBuilderDockWindow("Cross Compiler / SPIR-V", bottom);
        if (preset == 2) {
            auto graphDock = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.48f, nullptr, &center);
            ImGui::DockBuilderDockWindow("Graph Studio", graphDock);
            ImGui::DockBuilderDockWindow("Code", center);
        } else {
            ImGui::DockBuilderDockWindow("Code", center);
            ImGui::DockBuilderDockWindow("Graph Studio", center);
        }
        ImGui::DockBuilderFinish(id);
        if (preset == 1)
            ImGui::SetWindowFocus("Graph Studio");
    }
    void menu() {
        if (ImGui::BeginMainMenuBar()) {
            if (ImGui::BeginMenu("File")) {
                if (ImGui::MenuItem("Open project / shader...", "Ctrl+O")) {
                    openDialog = true;
                    picker.directory = root.generic_string();
                    picker.pathText = picker.directory;
                }
                if (ImGui::MenuItem("Save all", "Ctrl+S"))
                    save();
                if (ImGui::BeginMenu("New from template")) {
                    for (const auto &name : templateNames())
                        if (ImGui::MenuItem(name.c_str())) {
                            const auto directory = templatesRoot / name;
                            if (!fs::exists(directory / (name + ".cyshaderproj")))
                                createTemplate(name, directory);
                            openProject(directory / (name + ".cyshaderproj"));
                        }
                    ImGui::EndMenu();
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Workspace")) {
                const char *presets[] = {"Code IDE", "Nodal Studio", "Hybrid Split"};
                for (int i = 0; i < 3; ++i)
                    if (ImGui::MenuItem(presets[i], nullptr, preset == i)) {
                        preset = i;
                        layoutDirty = true;
                    }
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Commands", "Ctrl+Shift+P"))
                commandsOpen = true;
            if (ImGui::BeginMenu("Help")) {
                if (ImGui::MenuItem("Documentation", "F1") && help)
                    help("overview");
                if (ImGui::MenuItem("Code editing") && help)
                    help("code-editing");
                if (ImGui::MenuItem("Graph editing") && help)
                    help("graph-editing");
                if (ImGui::MenuItem("Preview and debugging") && help)
                    help("preview");
                ImGui::EndMenu();
            }
            ImGui::Separator();
            ImGui::TextUnformatted(project.name.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("%s", builds.busy() ? "Compiling..." : "Ready");
            ImGui::EndMainMenuBar();
        }
        auto &io = ImGui::GetIO();
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S))
            save();
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_O)) {
            openDialog = true;
            picker.directory = root.generic_string();
            picker.pathText = picker.directory;
        }
        if (io.KeyCtrl && io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_P))
            commandsOpen = true;
        if (ImGui::IsKeyPressed(ImGuiKey_F5))
            queueBuild();
        if (ImGui::IsKeyPressed(ImGuiKey_F1) && help)
            help("overview");
        std::vector<cyui::Command> commands = {{1, "Save all", "Ctrl+S", "Project", true, {}, false, false},
                                               {2, "Rebuild", "F5", "Build", true, {}, false, false},
                                               {3, "Code IDE", {}, "Workspace", true, {}, false, false},
                                               {4, "Nodal Studio", {}, "Workspace", true, {}, false, false},
                                               {5, "Hybrid Split", {}, "Workspace", true, {}, false, false},
                                               {6, "Capture PNG", {}, "Preview", true, {}, false, false},
                                               {7, "Play / Pause", {}, "Preview", true, {}, false, false}};
        const auto command = cyui::commandPalette("Command palette", commandsOpen, commandState, commands);
        if (command == 1)
            save();
        if (command == 2)
            queueBuild();
        if (command >= 3 && command <= 5) {
            preset = static_cast<int>(command) - 3;
            layoutDirty = true;
        }
        if (command == 6)
            capture(false);
        if (command == 7)
            playing = !playing;
        if (openDialog) {
            ImGui::Begin("Open project / shader", &openDialog);
            cyui::FileListing listing;
            listing.directory = picker.directory;
            std::error_code ec;
            std::uint64_t n = 1;
            for (const auto &entry : fs::directory_iterator(picker.directory, ec)) {
                cyui::FileEntry e;
                e.id = n++;
                e.name = entry.path().filename().string();
                e.directory = entry.is_directory();
                listing.entries.push_back(e);
            }
            listing.error = ec ? ec.message() : "";
            cyui::FilePickerOptions options;
            options.root = fs::path(picker.directory).root_path().generic_string();
            auto r = cyui::filePicker("Files", picker, listing, {650, 450}, options);
            if (r.navigate)
                picker.directory = r.directory;
            if (r.accepted && !r.paths.empty()) {
                openFile(r.paths[0]);
                openDialog = false;
            }
            if (r.cancelled)
                openDialog = false;
            ImGui::End();
        }
    }
    void explorer() {
        ImGui::Begin("Project");
        ImGui::TextWrapped("%s", projectPath.filename().string().c_str());
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", projectPath.string().c_str());
        if (ImGui::BeginCombo("Pass", project.passes[static_cast<std::size_t>(activePass)].name.c_str())) {
            for (std::size_t i = 0; i < project.passes.size(); ++i)
                if (ImGui::Selectable(project.passes[i].name.c_str(), activePass == static_cast<int>(i))) {
                    activePass = static_cast<int>(i);
                    queueBuild();
                }
            ImGui::EndCombo();
        }
        std::vector<cyui::HierarchyItem> items;
        std::vector<fs::path> paths;
        std::set<fs::path> unique;
        for (const auto &d : documents)
            unique.insert(d->path);
        for (const auto &g : project.graphs)
            unique.insert(root / g);
        for (const auto &p : unique) {
            paths.push_back(p);
            items.push_back({paths.size(), 0, p.filename().string(), p.extension().string()});
        }
        cyui::HierarchyOptions options;
        options.readOnly = true;
        options.visibility = false;
        options.locking = false;
        cyui::hierarchy("Project files", hierarchyState, items, {0, 250}, options);
        if (!hierarchyState.selection.empty() && hierarchyState.selection[0] != hierarchySelection) {
            hierarchySelection = hierarchyState.selection[0];
            selectDocument = true;
            const auto index = hierarchyState.selection[0] - 1;
            if (index < paths.size()) {
                if (paths[index].extension() == ".cygraph") {
                    if (graphPath.empty() || root / graphPath != paths[index])
                        openFile(paths[index]);
                } else
                    for (std::size_t i = 0; i < documents.size(); ++i)
                        if (documents[i]->path == paths[index])
                            activeDocument = static_cast<int>(i);
            }
        }
        ImGui::Separator();
        ImGui::TextWrapped("%s", lsp.status().c_str());
        if (ImGui::Button("Rebuild (F5)"))
            queueBuild();
        ImGui::End();
    }
    void code() {
        ImGui::Begin("Code");
        if (ImGui::BeginTabBar("Documents", ImGuiTabBarFlags_Reorderable)) {
            for (std::size_t i = 0; i < documents.size(); ++i) {
                auto &d = *documents[i];
                const std::string label = d.path.filename().string() + "###" + d.path.string();
                ImGuiTabItemFlags flags = d.dirty ? ImGuiTabItemFlags_UnsavedDocument : 0;
                if (selectDocument && activeDocument == static_cast<int>(i))
                    flags |= ImGuiTabItemFlags_SetSelected;
                if (ImGui::BeginTabItem(label.c_str(), nullptr, flags)) {
                    activeDocument = static_cast<int>(i);
                    selectDocument = false;
                    if (d.editor->draw("Source")) {
                        d.dirty = true;
                        resolver->setBuffer(d.path, d.editor->text());
                        lsp.change(d.path, d.editor->text(), ++d.version);
                        queueBuild();
                    }
                    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
                        const auto pos = d.editor->native().GetMainCursorPosition();
                        if (ImGui::IsKeyPressed(ImGuiKey_F12))
                            lspRequests[lsp.request("textDocument/definition", position(d, pos))] = {
                                "definition", &d};
                        if (ImGui::GetIO().KeyCtrl && ImGui::GetIO().KeyShift &&
                            ImGui::IsKeyPressed(ImGuiKey_Space))
                            lspRequests[lsp.request("textDocument/signatureHelp", position(d, pos))] = {
                                "signature", &d};
                    }
                    ImGui::EndTabItem();
                }
            }
            ImGui::EndTabBar();
        }
        if (documents.empty())
            ImGui::TextWrapped("Open a code file or create a template from File.");
        ImGui::End();
    }
    void graphPanel() {
        ImGui::Begin("Graph Studio");
        if (graph) {
            const char *contexts[] = {"Material", "PostProcess", "UI", "Compute", "Vfx"};
            if (ImGui::Combo("Context", &context, contexts, 5)) {
                graph->options.context =
                    CyNodalGraphShader::makeContext(static_cast<CyNodalGraphShader::BuiltinContext>(context));
                graph->markDirty();
            }
            int mode = static_cast<int>(graph->graph.mode);
            if (ImGui::Combo("Execution", &mode, "Dataflow\0Imperative\0"))
                graph->edit([&](auto &g) { g.mode = static_cast<CyNodalGraphShader::ExecutionMode>(mode); });
            if (ImGui::Button("Undo"))
                graph->undo();
            ImGui::SameLine();
            if (ImGui::Button("Redo"))
                graph->redo();
            if (ImGui::BeginTabBar("Graph panels")) {
                if (ImGui::BeginTabItem("Canvas")) {
                    if (graphFitFrames > 0 && !graph->graph.nodes.empty()) {
                        graph->canvas.reveal = graph->graph.nodes.begin()->first;
                        --graphFitFrames;
                    }
                    CyNodalGraphShader::UI::DrawGraphCanvas(
                        *graph, {0, std::max(120.0f, ImGui::GetContentRegionAvail().y - 155)});
                    CyNodalGraphShader::UI::DrawNodePalette(*graph, {0, 145});
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Node Inspector")) {
                    CyNodalGraphShader::UI::DrawInspector(*graph, {0, 220});
                    CyNodalGraphShader::UI::DrawVariablesPanel(*graph, {0, 180});
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Custom Code")) {
                    CyNodalGraphShader::UI::DrawCustomCodePanel(*graph);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Generated")) {
                    generated.draw("Generated graph");
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
        } else
            ImGui::TextWrapped("Choose Nodal Material, Nodal UI or Hybrid Graph+Code "
                               "in File > New from template.");
        ImGui::End();
    }
    void parameterMembers(const std::vector<CyShaderConverter::BufferMember> &members) {
        for (const auto &member : members) {
            if (!member.members.empty()) {
                if (ImGui::TreeNode(member.name.c_str())) {
                    parameterMembers(member.members);
                    ImGui::TreePop();
                }
                continue;
            }
            if (isBuiltin(member.name)) {
                ImGui::TextDisabled("%s (automatic)", member.name.c_str());
                continue;
            }
            auto &value = preview.parameters[member.name];
            const auto count = std::clamp(member.type.vectorSize * member.type.columns, 1u, 16u);
            if (value.size != count) {
                value.size = static_cast<std::uint8_t>(count);
                if (member.name == "uTint" || member.name == "uBaseColor")
                    value = {0.85, 0.25, 0.15, 1};
            }
            std::array<float, 16> fields{};
            for (std::size_t i = 0; i < count; ++i)
                fields[i] = static_cast<float>(value.data[i]);
            auto a = annotations[member.name];
            bool changed = false;
            ImGui::PushID(member.name.c_str());
            if ((a.color || member.name == "uTint" || member.name == "uBaseColor") && count >= 3)
                changed = count == 3 ? ImGui::ColorEdit3(member.name.c_str(), fields.data(),
                                                         ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR)
                                     : ImGui::ColorEdit4(member.name.c_str(), fields.data(),
                                                         ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
            else if (a.minimum && a.maximum && count <= 4)
                changed = ImGui::SliderScalarN(member.name.c_str(), ImGuiDataType_Float, fields.data(),
                                               static_cast<int>(count), &*a.minimum, &*a.maximum);
            else
                changed = ImGui::DragScalarN(member.name.c_str(), ImGuiDataType_Float, fields.data(),
                                             static_cast<int>(count), a.step.value_or(0.01f));
            if (changed)
                for (std::size_t i = 0; i < count; ++i)
                    value.data[i] = fields[i];
            ImGui::PopID();
        }
    }
    void parameters() {
        ImGui::Begin("Parameters");
        if (artifact) {
            for (const auto &resource : artifact->compiled.reflection.resources) {
                ImGui::PushID(resource.name.c_str());
                ImGui::Text("%s  [set %u, binding %u]", resource.name.c_str(), resource.descriptorSet,
                            resource.binding);
                if (!resource.members.empty())
                    parameterMembers(resource.members);
                if (resource.kind == CyShaderConverter::ResourceKind::SampledImage ||
                    resource.kind == CyShaderConverter::ResourceKind::SeparateImage) {
                    char path[1024]{};
                    const auto text = preview.textures[resource.name].string();
                    std::memcpy(path, text.data(), std::min(text.size(), sizeof(path) - 1));
                    if (ImGui::InputText("Texture path", path, sizeof(path),
                                         ImGuiInputTextFlags_EnterReturnsTrue)) {
                        preview.textures[resource.name] = path;
                        engine.submit(artifact);
                    }
                }
                ImGui::PopID();
            }
            std::vector<CyShaderConverter::BufferMember> cpuParameters;
            for (const auto &instruction : artifact->graph.preshader.instructions)
                if (instruction.op == CyNodalGraphShader::Op::Uniform) {
                    CyShaderConverter::BufferMember member;
                    member.name = instruction.symbol;
                    member.type.vectorSize = instruction.type.rows;
                    member.type.columns = instruction.type.cols;
                    cpuParameters.push_back(member);
                }
            if (!cpuParameters.empty()) {
                ImGui::SeparatorText("CPU preshader parameters");
                parameterMembers(cpuParameters);
            }
            if (ImGui::Button("Reset defaults")) {
                for (auto it = project.parameters.begin(); it != project.parameters.end(); ++it) {
                    auto &v = preview.parameters[it.key()];
                    if (it.value().is_array())
                        for (std::size_t i = 0; i < v.size && i < it.value().size(); ++i)
                            v.data[i] = it.value()[i].get<double>();
                    else if (it.value().is_number())
                        v = CyNodalGraphShader::Value(it.value().get<double>());
                }
            }
        } else
            ImGui::TextWrapped("Parameters appear from the first valid shader reflection.");
        ImGui::End();
    }
    void capture(bool hdr) {
        try {
            captureImpl(hdr);
        } catch (const std::exception &e) {
            error = e.what();
        }
    }
    void captureImpl(bool hdr) {
        if (auto f = engine.latest()) {
            auto path = root / (hdr ? "capture.hdr" : "capture.png");
            f->capture(path, hdr);
            error = "Saved " + path.string();
        }
    }
    void viewportPanel() {
        ImGui::Begin("Preview & GPU Debug");
        int mode = static_cast<int>(preview.mode);
        int resolution[2] = {preview.width, preview.height};
        if (ImGui::InputInt2("Resolution", resolution)) {
            preview.width = std::clamp(resolution[0], 8, 2048);
            preview.height = std::clamp(resolution[1], 8, 2048);
        }
        if (ImGui::Combo("Mode", &mode, "Frame2D\0Mesh3D\0UiFrame\0ComputeLab\0MultiPass\0")) {
            preview.mode = static_cast<PreviewMode>(mode);
            queueBuild();
        }
        if (ImGui::Button(playing ? "Pause" : "Play"))
            playing = !playing;
        ImGui::SameLine();
        if (ImGui::Button("Step")) {
            playing = false;
            step = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset")) {
            time = 0;
            frameNumber = 0;
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(65);
        ImGui::DragFloat("Speed", &speed, 0.05f, 0, 10);
        ImGui::Text("t %.3f  frame %u", time, frameNumber);
        ImGui::SameLine();
        if (ImGui::Button("PNG"))
            capture(false);
        ImGui::SameLine();
        if (ImGui::Button("HDR"))
            capture(true);
        if (ImGui::Combo("Channels", &channel,
                         "RGB\0R\0G\0B\0A\0Luminance\0False Color HDR\0NaN / "
                         "Inf\0Wireframe\0Normals\0UVs\0"))
            preview.channel = static_cast<PreviewChannel>(channel);
        if (preview.mode == PreviewMode::Frame2D)
            ImGui::Checkbox("Previous frame feedback (iChannel0)", &preview.feedback);
        if (preview.mode == PreviewMode::Mesh3D) {
            const char *meshes[] = {"Sphere", "ShaderBall", "Cube", "Plane", "Torus"};
            if (ImGui::BeginCombo("Mesh", preview.mesh.c_str())) {
                for (auto mesh : meshes)
                    if (ImGui::Selectable(mesh, preview.mesh == mesh)) {
                        preview.mesh = mesh;
                        if (artifact)
                            engine.submit(artifact);
                    }
                ImGui::EndCombo();
            }
            if (ImGui::InputTextWithHint("Import mesh", ".obj / .glb path", meshImport, sizeof(meshImport),
                                         ImGuiInputTextFlags_EnterReturnsTrue)) {
                preview.mesh = meshImport;
                if (artifact)
                    engine.submit(artifact);
            }
            ImGui::Checkbox("Skybox", &preview.skybox);
            if (ImGui::InputTextWithHint("Environment", ".hdr / image path (empty=procedural)",
                                         environmentImport, sizeof(environmentImport),
                                         ImGuiInputTextFlags_EnterReturnsTrue))
                preview.environment = environmentImport;
        }
        if (preview.mode == PreviewMode::ComputeLab) {
            int dispatch[3] = {static_cast<int>(preview.dispatch[0]), static_cast<int>(preview.dispatch[1]),
                               static_cast<int>(preview.dispatch[2])};
            if (ImGui::InputInt3("Groups (0=auto)", dispatch))
                for (int i = 0; i < 3; ++i)
                    preview.dispatch[static_cast<std::size_t>(i)] =
                        static_cast<std::uint32_t>(std::clamp(dispatch[i], 0, 65535));
        }
        auto f = engine.latest();
        if (f) {
            auto pixels =
                f->display(static_cast<PreviewChannel>(channel), preview.mode == PreviewMode::UiFrame);
            auto texture = upload(pixels, f->width, f->height);
            const auto available = ImGui::GetContentRegionAvail();
            const float reserve = preview.mode == PreviewMode::ComputeLab ? 300.0f : 105.0f;
            const float side = std::max(32.0f, std::min(available.x, available.y - reserve));
            cyui::ImageData image;
            image.texture = texture;
            image.width = f->width;
            image.height = f->height;
            const auto response = cyui::viewport("Vulkan preview", viewport, image, {available.x, side},
                                                 preview.mode == PreviewMode::Mesh3D);
            if (response.uv.x >= 0 && response.uv.y >= 0 && response.uv.x < 1 && response.uv.y < 1) {
                int x = static_cast<int>(response.uv.x * static_cast<float>(f->width)),
                    y = static_cast<int>(response.uv.y * static_cast<float>(f->height));
                preview.mouse = {static_cast<float>(x), static_cast<float>(y),
                                 ImGui::IsMouseDown(0) ? 1.0f : 0.0f, 0};
                auto p = f->pixel(x, y);
                ImGui::BeginTooltip();
                ImGui::Text("Pixel (%d, %d) UV (%.4f, %.4f)", x, y, response.uv.x, response.uv.y);
                ImGui::Text("RGBA32F %.7g %.7g %.7g %.7g", p.rgba[0], p.rgba[1], p.rgba[2], p.rgba[3]);
                ImGui::Text("Luminance %.7g  NaN %s  Inf %s", p.luminance, p.nan ? "YES" : "no",
                            p.infinite ? "YES" : "no");
                ImGui::Image(ImTextureRef(texture), {135, 135},
                             {static_cast<float>(x - 4) / static_cast<float>(f->width),
                              static_cast<float>(y - 4) / static_cast<float>(f->height)},
                             {static_cast<float>(x + 5) / static_cast<float>(f->width),
                              static_cast<float>(y + 5) / static_cast<float>(f->height)});
                ImGui::EndTooltip();
            } else
                preview.mouse = {-1, -1, 0, 0};
            if (f->validationEnabled)
                ImGui::Text("GPU %.2f us   Validation errors %u", f->gpuMicroseconds, f->validationErrors);
            else
                ImGui::Text("GPU %.2f us   Validation off", f->gpuMicroseconds);
            for (std::size_t i = 0; i < f->passMicroseconds.size(); ++i)
                ImGui::Text("Pass %zu: %.2f us", i, f->passMicroseconds[i]);
            if (lastFrameSerial != f->serial) {
                lastFrameSerial = f->serial;
                timings.push_back({static_cast<double>(f->serial), f->gpuMicroseconds});
                if (timings.size() > 240)
                    timings.erase(timings.begin());
                if (!f->storageValues.empty()) {
                    for (std::size_t i = 0; i < std::min<std::size_t>(64, f->storageValues.size()); ++i)
                        grid.setText(i / 4, i % 4, std::to_string(f->storageValues[i]));
                    grid.clearHistory();
                }
            }
            if (!timings.empty()) {
                plotState.x.range = {timings.front().x, timings.back().x + 1};
                plotState.y.range = {0, std::max(100.0, f->gpuMicroseconds * 1.5)};
                cyui::PlotSeries series;
                series.id = 1;
                series.label = "GPU us";
                series.points = timings;
                cyui::plot("GPU timestamps", plotState, {&series, 1}, {0, 65});
            }
            if (preview.mode == PreviewMode::ComputeLab) {
                cyui::GridOptions opts;
                opts.readOnly = true;
                opts.toolbar = false;
                cyui::dataGrid("Storage buffer", gridState, grid, {0, 160}, opts);
            }
        } else
            ImGui::TextWrapped("Waiting for a valid GPU pipeline...");
        ImGui::TextWrapped("%s", engine.status().c_str());
        ImGui::End();
    }
    void converter() {
        ImGui::Begin("Cross Compiler / SPIR-V");
        if (artifact && ImGui::BeginTabBar("Compiler views")) {
            if (ImGui::BeginTabItem("Cross compiler")) {
                if (ImGui::Combo("Target", &targetLanguage, "Slang\0GLSL\0HLSL\0"))
                    translated.setText(artifact->translations.at(
                        static_cast<CyShaderConverter::ShaderLanguage>(targetLanguage + 1)));
                ImGui::SameLine();
                if (ImGui::Button("Export"))
                    writeText(root / (targetLanguage == 0   ? "export.slang"
                                      : targetLanguage == 1 ? "export.glsl"
                                                            : "export.hlsl"),
                              translated.text());
                translated.draw("Translation");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("SPIR-V")) {
                ImGui::Text("%zu bytes", artifact->compiled.spirv.size() * 4);
                ImGui::SameLine();
                if (ImGui::Button("Export .spv")) {
                    const auto &words = artifact->compiled.spirv;
                    writeText(root / "export.spv",
                              {reinterpret_cast<const char *>(words.data()), words.size() * 4});
                }
                disassembly.draw("Disassembly");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Diff O0 / O2")) {
                cyui::diffViewer("SPIR-V diff", diffState, diff);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Reflection")) {
                const auto text = artifact->compiled.reflection.ToJson();
                ImGui::TextUnformatted(text.c_str());
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();
    }
    void diagnostics() {
        ImGui::Begin("Diagnostics");
        std::vector<cyui::Diagnostic> rows;
        auto all = compilerDiagnostics;
        all.insert(all.end(), lspDiagnostics.begin(), lspDiagnostics.end());
        for (std::size_t i = 0; i < all.size(); ++i) {
            const auto &d = all[i];
            rows.push_back({i + 1,
                            d.severity == CyShaderConverter::DiagnosticSeverity::Error
                                ? cyui::LogLevel::error
                                : cyui::LogLevel::warning,
                            d.file, d.message, static_cast<int>(d.line), static_cast<int>(d.column)});
        }
        for (auto &doc : documents)
            doc->editor->native().ClearMarkers();
        for (const auto &d : all)
            for (auto &doc : documents)
                if (doc->path == fs::path(d.file))
                    doc->editor->native().AddMarker(d.line ? d.line - 1 : 0, cyui::palette().error, 0,
                                                    d.message, d.message);
        const auto clicked = cyui::diagnosticList(
            "Unified diagnostics", rows, {0, std::max(50.0f, ImGui::GetContentRegionAvail().y - 25)});
        if (clicked)
            navigate(all.at(static_cast<std::size_t>(clicked - 1)));
        if (all.empty())
            ImGui::TextDisabled("No diagnostics");
        if (!error.empty())
            ImGui::TextWrapped("%s", error.c_str());
        ImGui::End();
    }
};
Workspace::Workspace(fs::path directory, fs::path slangd, VulkanPreviewEngine::Upload upload)
    : impl_(std::make_unique<Impl>(directory, std::move(slangd), std::move(upload))) {
    const auto path = directory / "SlangPBR";
    if (!fs::exists(path / "SlangPBR.cyshaderproj"))
        createTemplate("SlangPBR", path);
    impl_->openProject(path / "SlangPBR.cyshaderproj");
}
Workspace::~Workspace() = default;
void Workspace::setHelpHandler(std::function<void(std::string_view)> handler) {
    impl_->help = std::move(handler);
}
std::string Workspace::activeCode() const {
    auto *document = impl_->active();
    return document ? document->editor->text() : std::string{};
}
void Workspace::setActiveCode(std::string source) {
    if (auto *document = impl_->active()) {
        document->editor->setText(source);
        document->dirty = true;
        impl_->resolver->setBuffer(document->path, source);
        impl_->lsp.change(document->path, source, ++document->version);
        impl_->queueBuild();
    }
}
std::uint64_t Workspace::previewRevision() const {
    auto frame = impl_->engine.latest();
    return frame ? frame->revision : 0;
}
bool Workspace::compilerHasErrors() const {
    return std::any_of(impl_->compilerDiagnostics.begin(), impl_->compilerDiagnostics.end(),
                       [](const auto &diagnostic) {
                           return diagnostic.severity == CyShaderConverter::DiagnosticSeverity::Error;
                       });
}
void Workspace::openProject(const fs::path &path) { impl_->openProject(path); }
void Workspace::openFile(const fs::path &path) { impl_->openFile(path); }
void Workspace::draw() {
    try {
        impl_->tick();
        impl_->menu();
        impl_->dock();
        impl_->explorer();
        impl_->code();
        impl_->graphPanel();
        impl_->parameters();
        impl_->viewportPanel();
        impl_->converter();
        impl_->diagnostics();
    } catch (const std::exception &e) {
        impl_->error = e.what();
    }
}
bool Workspace::hasPreview() const { return static_cast<bool>(impl_->engine.latest()); }
std::string Workspace::status() const { return impl_->error.empty() ? impl_->engine.status() : impl_->error; }
} // namespace CyShaderEditor
