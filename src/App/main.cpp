#include <CyShaderEditor/LspClient.h>
#include <CyShaderEditor/Workspace.h>
#include <SDL3/SDL.h>
#include <cmath>
#include <cyui/Theme.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <iostream>

int main(int argc, char **argv) {
    using namespace CyShaderEditor;
    int frameLimit = 0;
    bool verifyLiveEdit = false;
    fs::path project, capture;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--frames" && i + 1 < argc)
            frameLimit = std::stoi(argv[++i]);
        else if (arg == "--capture" && i + 1 < argc)
            capture = argv[++i];
        else if (arg == "--project" && i + 1 < argc)
            project = argv[++i];
        else if (arg == "--verify-live-edit")
            verifyLiveEdit = true;
        else if (arg == "--generate-templates" && i + 1 < argc) {
            const fs::path directory = argv[++i];
            for (const auto &name : templateNames())
                createTemplate(name, directory / name);
            std::cout << "Generated six templates in " << directory.string() << '\n';
            return 0;
        } else if (arg == "--help") {
            std::cout << "CyShaderEditor [--project file.cyshaderproj] [--frames N] "
                         "[--capture file.png]\n";
            return 0;
        }
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << SDL_GetError() << '\n';
        return 1;
    }
    SDL_Window *window =
        SDL_CreateWindow("CyShaderEditor", 1600, 1000, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        std::cerr << SDL_GetError() << '\n';
        SDL_Quit();
        return 1;
    }
    SDL_Renderer *renderer = SDL_CreateRenderer(window, "vulkan");
    if (!renderer)
        renderer = SDL_CreateRenderer(window, nullptr);
    if (!renderer) {
        std::cerr << SDL_GetError() << '\n';
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderVSync(renderer, 1);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.IniFilename = nullptr;
    cyui::FontConfig fonts;
    fonts.size = 16.0f;
    cyui::loadFonts(fonts);
    cyui::apply();
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);
    SDL_Texture *texture = nullptr;
    int textureWidth = 0, textureHeight = 0;
    int result = 0;
    try {
        auto upload = [&](std::span<const std::uint32_t> pixels, int width, int height) -> ImTextureID {
            if (!texture || width != textureWidth || height != textureHeight) {
                if (texture)
                    SDL_DestroyTexture(texture);
                texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING,
                                            width, height);
                textureWidth = width;
                textureHeight = height;
                if (!texture)
                    throw std::runtime_error(SDL_GetError());
            }
            if (!SDL_UpdateTexture(texture, nullptr, pixels.data(), width * 4))
                throw std::runtime_error(SDL_GetError());
            return reinterpret_cast<ImTextureID>(texture);
        };
        Workspace workspace(fs::path(SDL_GetBasePath()) / "workspace", EDITOR_SLANGD, upload);
        workspace.setHelpHandler([](std::string_view page) {
            const auto manual = fs::path(SDL_GetBasePath()) / "Documentation" / "Documentation.html";
            if (!fs::is_regular_file(manual)) {
                std::cerr << "Manual not found: " << manual.string() << '\n';
                return;
            }
            const auto url = fileUri(manual) + "#/en/" + std::string(page);
            if (!SDL_OpenURL(url.c_str()))
                std::cerr << SDL_GetError() << '\n';
        });
        if (!project.empty())
            workspace.openProject(project);
        bool running = true;
        int frames = 0;
        int liveEditStage = 0;
        std::uint64_t validRevision = 0;
        std::string originalCode;
        const auto start = std::chrono::steady_clock::now();
        while (running) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                ImGui_ImplSDL3_ProcessEvent(&event);
                if (event.type == SDL_EVENT_QUIT)
                    running = false;
                if (event.type == SDL_EVENT_DROP_FILE && event.drop.data)
                    workspace.openFile(event.drop.data);
            }
            ImGui_ImplSDLRenderer3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
            workspace.draw();
            ImGui::Render();
            SDL_SetRenderDrawColor(renderer, 18, 20, 28, 255);
            SDL_RenderClear(renderer);
            ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
            ++frames;
            if (verifyLiveEdit) {
                if (liveEditStage == 0 && workspace.hasPreview()) {
                    validRevision = workspace.previewRevision();
                    originalCode = workspace.activeCode();
                    workspace.setActiveCode(originalCode + "\nSYNTAX_ERROR_FOR_LIVE_EDIT_TEST\n");
                    liveEditStage = 1;
                } else if (liveEditStage == 1 && workspace.compilerHasErrors()) {
                    if (workspace.previewRevision() != validRevision)
                        throw std::runtime_error("Invalid source replaced the valid GPU pipeline");
                    workspace.setActiveCode(originalCode);
                    liveEditStage = 2;
                } else if (liveEditStage == 2 && workspace.previewRevision() > validRevision &&
                           !workspace.compilerHasErrors()) {
                    liveEditStage = 3;
                    std::cout << "Live edit valid -> invalid -> valid: PASS\n";
                }
            }
            if (frameLimit > 0 && frames >= frameLimit && workspace.hasPreview() &&
                (!verifyLiveEdit || liveEditStage == 3))
                running = false;
            if (frameLimit > 0 && std::chrono::steady_clock::now() - start > std::chrono::seconds(60)) {
                std::cerr << "Launch timeout: " << workspace.status() << '\n';
                result = 2;
                running = false;
            }
            if (!running && !capture.empty()) {
                auto *surface = SDL_RenderReadPixels(renderer, nullptr);
                if (surface) {
                    auto *converted = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
                    if (converted) {
                        PreviewFrame image;
                        image.width = converted->w;
                        image.height = converted->h;
                        image.rgba.resize(static_cast<std::size_t>(image.width) *
                                          static_cast<std::size_t>(image.height) * 4);
                        for (int y = 0; y < image.height; ++y) {
                            auto *line = static_cast<const unsigned char *>(converted->pixels) +
                                         static_cast<std::ptrdiff_t>(y) * converted->pitch;
                            for (int x = 0; x < image.width * 4; ++x)
                                image.rgba[(static_cast<std::size_t>(y) *
                                            static_cast<std::size_t>(image.width) * 4) +
                                           static_cast<std::size_t>(x)] =
                                    std::pow(static_cast<float>(line[x]) / 255.0f, 2.2f);
                        }
                        image.capture(capture);
                        SDL_DestroySurface(converted);
                    }
                    SDL_DestroySurface(surface);
                }
            }
            SDL_RenderPresent(renderer);
            if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)
                SDL_Delay(20);
        }
        std::cout << "CyShaderEditor: " << workspace.status() << "; UI=" << SDL_GetRendererName(renderer)
                  << "; preview=" << (workspace.hasPreview() ? "ready" : "none") << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        result = 1;
    }
    if (texture)
        SDL_DestroyTexture(texture);
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
