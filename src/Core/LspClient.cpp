#include <CyShaderEditor/LspClient.h>
#include <cctype>
#include <charconv>
#include <condition_variable>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#else
#include <pthread.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
namespace CyShaderEditor {
std::string JsonRpcFramer::frame(std::string_view body) {
    return "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + std::string(body);
}
std::vector<std::string> JsonRpcFramer::feed(std::string_view bytes) {
    constexpr std::size_t maxBody = 16 * 1024 * 1024;
    buffer_.append(bytes);
    std::vector<std::string> frames;
    for (;;) {
        auto end = buffer_.find("\r\n\r\n");
        if (end == std::string::npos) {
            if (buffer_.size() > 8192)
                throw std::invalid_argument("LSP header too large");
            break;
        }
        if (end > 8192)
            throw std::invalid_argument("LSP header too large");
        std::optional<std::size_t> length;
        std::size_t at = 0;
        while (at < end) {
            auto next = buffer_.find("\r\n", at);
            auto line = buffer_.substr(at, next - at);
            auto colon = line.find(':');
            if (colon == std::string::npos)
                throw std::invalid_argument("Invalid LSP header");
            auto name = line.substr(0, colon);
            for (auto &c : name)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (name == "content-length") {
                if (length)
                    throw std::invalid_argument("Duplicate Content-Length");
                auto value = std::string_view(line).substr(colon + 1);
                while (!value.empty() && value.front() == ' ')
                    value.remove_prefix(1);
                while (!value.empty() && value.back() == ' ')
                    value.remove_suffix(1);
                std::size_t n = 0;
                auto parsed = std::from_chars(value.data(), value.data() + value.size(), n);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || n > maxBody)
                    throw std::invalid_argument("Invalid Content-Length");
                length = n;
            }
            at = next + 2;
        }
        if (!length)
            throw std::invalid_argument("Missing Content-Length");
        if (buffer_.size() - end - 4 < *length)
            break;
        frames.push_back(buffer_.substr(end + 4, *length));
        buffer_.erase(0, end + 4 + *length);
    }
    return frames;
}
std::string fileUri(const fs::path &path) {
    auto s = fs::absolute(path).lexically_normal().generic_string();
    std::string result = "file://";
    if (s.empty() || s.front() != '/')
        result += '/';
    const char *hex = "0123456789ABCDEF";
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '/' || c == ':' || c == '-' || c == '_' || c == '.' || c == '~')
            result += static_cast<char>(c);
        else {
            result += '%';
            result += hex[c >> 4];
            result += hex[c & 15];
        }
    }
    return result;
}
fs::path uriFile(std::string_view uri) {
    if (!uri.starts_with("file://"))
        throw std::invalid_argument("Expected file URI");
    uri.remove_prefix(7);
    std::string s;
    for (std::size_t i = 0; i < uri.size(); ++i) {
        if (uri[i] == '%' && i + 2 < uri.size()) {
            unsigned value = 0;
            auto r = std::from_chars(uri.data() + i + 1, uri.data() + i + 3, value, 16);
            if (r.ec != std::errc{})
                throw std::invalid_argument("Invalid URI escape");
            s += static_cast<char>(value);
            i += 2;
        } else
            s += uri[i];
    }
#ifdef _WIN32
    if (s.size() > 2 && s[0] == '/' && s[2] == ':')
        s.erase(0, 1);
#endif
    return fs::path(s);
}
struct LspClient::Impl {
    std::atomic<bool> alive{false}, initialized{false};
    std::atomic<std::uint64_t> nextId{2};
    std::mutex mutex, writeMutex;
    std::condition_variable_any writeCv;
    std::deque<Json> outgoing;
    std::vector<Json> messages, pending;
    std::string state = "slangd unavailable — compiler diagnostics and builtin completion active";
    std::jthread reader;
    std::jthread writer;
#ifdef _WIN32
    HANDLE process = nullptr, input = nullptr, output = nullptr;
#else
    pid_t process = -1;
    int input = -1, output = -1;
#endif
    bool write(const Json &j) {
        std::lock_guard lock(writeMutex);
        const auto framed = JsonRpcFramer::frame(j.dump());
        std::size_t at = 0;
        while (alive && at < framed.size()) {
#ifdef _WIN32
            DWORD count = 0;
            if (!WriteFile(input, framed.data() + at, static_cast<DWORD>(framed.size() - at), &count,
                           nullptr) ||
                count == 0)
                return false;
#else
            const auto count = ::write(input, framed.data() + at, framed.size() - at);
            if (count <= 0)
                return false;
#endif
            at += static_cast<std::size_t>(count);
        }
        return at == framed.size();
    }
    void send(Json j) {
        std::lock_guard lock(mutex);
        if (initialized)
            outgoing.push_back(std::move(j));
        else if (alive)
            pending.push_back(std::move(j));
        writeCv.notify_all();
    }
    void enqueue(Json j) {
        std::lock_guard lock(mutex);
        outgoing.push_back(std::move(j));
        writeCv.notify_all();
    }
    void writeLoop(std::stop_token stop) {
#ifndef _WIN32
        sigset_t signals;
        sigemptyset(&signals);
        sigaddset(&signals, SIGPIPE);
        pthread_sigmask(SIG_BLOCK, &signals, nullptr);
#endif
        while (!stop.stop_requested()) {
            Json message;
            {
                std::unique_lock lock(mutex);
                writeCv.wait(lock, stop, [&] { return !outgoing.empty() || !alive; });
                if (stop.stop_requested() || !alive)
                    break;
                message = std::move(outgoing.front());
                outgoing.pop_front();
            }
            if (!write(message)) {
                alive = false;
                initialized = false;
                break;
            }
        }
    }
    void read() {
        JsonRpcFramer framer;
        char bytes[8192];
        try {
            while (alive) {
#ifdef _WIN32
                DWORD count = 0;
                if (!ReadFile(output, bytes, sizeof(bytes), &count, nullptr) || count == 0)
                    break;
#else
                const auto count = ::read(output, bytes, sizeof(bytes));
                if (count <= 0)
                    break;
#endif
                for (const auto &frame : framer.feed({bytes, static_cast<std::size_t>(count)})) {
                    auto j = Json::parse(frame);
                    if (j.contains("id") && j["id"] == 1 && j.contains("result")) {
                        std::lock_guard lock(mutex);
                        outgoing.push_back(
                            {{"jsonrpc", "2.0"}, {"method", "initialized"}, {"params", Json::object()}});
                        initialized = true;
                        state = "slangd connected";
                        for (const auto &p : pending)
                            outgoing.push_back(p);
                        pending.clear();
                        writeCv.notify_all();
                    } else if (j.contains("method") && j.contains("id")) { // Reply to server requests, never
                                                                           // leave them pending.
                        Json result = nullptr;
                        if (j["method"] == "workspace/configuration") {
                            result = Json::array();
                            for (std::size_t i = 0; i < j["params"]["items"].size(); ++i)
                                result.push_back(Json::object());
                        }
                        enqueue({{"jsonrpc", "2.0"}, {"id", j["id"]}, {"result", result}});
                    } else {
                        std::lock_guard lock(mutex);
                        if (messages.size() < 4096)
                            messages.push_back(std::move(j));
                    }
                }
            }
        } catch (const std::exception &e) {
            std::lock_guard lock(mutex);
            state = e.what();
        }
        alive = false;
        initialized = false;
    }
};
LspClient::LspClient() : impl_(std::make_unique<Impl>()) {}
LspClient::~LspClient() { stop(); }
bool LspClient::start(const fs::path &executable, const fs::path &root) {
    stop();
    {
        std::lock_guard lock(impl_->mutex);
        impl_->state = "slangd unavailable — compiler diagnostics and builtin completion active";
    }
    if (!fs::is_regular_file(executable))
        return false;
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE childInput = nullptr, childOutput = nullptr;
    if (!CreatePipe(&childInput, &impl_->input, &sa, 0))
        return false;
    if (!CreatePipe(&impl_->output, &childOutput, &sa, 0)) {
        CloseHandle(childInput);
        CloseHandle(impl_->input);
        impl_->input = nullptr;
        return false;
    }
    SetHandleInformation(impl_->input, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(impl_->output, HANDLE_FLAG_INHERIT, 0);
    HANDLE nullFile = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                  OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = childInput;
    si.hStdOutput = childOutput;
    si.hStdError = nullFile;
    PROCESS_INFORMATION pi{};
    auto command = L"\"" + executable.wstring() + L"\"";
    BOOL ok = CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                             nullptr, nullptr, &si, &pi);
    CloseHandle(childInput);
    CloseHandle(childOutput);
    if (nullFile != INVALID_HANDLE_VALUE)
        CloseHandle(nullFile);
    if (!ok) {
        CloseHandle(impl_->input);
        CloseHandle(impl_->output);
        impl_->input = nullptr;
        impl_->output = nullptr;
        return false;
    }
    CloseHandle(pi.hThread);
    impl_->process = pi.hProcess;
#else
    int in[2], out[2];
    if (pipe(in) != 0)
        return false;
    if (pipe(out) != 0) {
        ::close(in[0]);
        ::close(in[1]);
        return false;
    }
    impl_->process = fork();
    if (impl_->process == 0) {
        dup2(in[0], STDIN_FILENO);
        dup2(out[1], STDOUT_FILENO);
        ::close(in[1]);
        ::close(out[0]);
        execl(executable.c_str(), executable.c_str(), static_cast<char *>(nullptr));
        _exit(127);
    }
    ::close(in[0]);
    ::close(out[1]);
    impl_->input = in[1];
    impl_->output = out[0];
    if (impl_->process < 0)
        return false;
#endif
    impl_->alive = true;
    {
        std::lock_guard lock(impl_->mutex);
        impl_->state = "Connecting to slangd...";
    }
    impl_->initialized = false;
    impl_->writer = std::jthread([this](std::stop_token stop) { impl_->writeLoop(stop); });
    impl_->enqueue(
        {{"jsonrpc", "2.0"},
         {"id", 1},
         {"method", "initialize"},
         {"params",
          {{"processId", nullptr},
           {"rootUri", fileUri(root)},
           {"capabilities",
            {{"textDocument", {{"completion", {{"completionItem", {{"snippetSupport", false}}}}}}}}}}}});
    impl_->reader = std::jthread([this] { impl_->read(); });
    return true;
}
void LspClient::stop() {
    if (!impl_)
        return;
    if (impl_->alive) {
        impl_->enqueue(
            {{"jsonrpc", "2.0"}, {"id", impl_->nextId++}, {"method", "shutdown"}, {"params", nullptr}});
        impl_->enqueue({{"jsonrpc", "2.0"}, {"method", "exit"}});
    }
#ifdef _WIN32
    if (impl_->process) {
        if (WaitForSingleObject(impl_->process, 500) == WAIT_TIMEOUT)
            TerminateProcess(impl_->process, 0);
    }
    impl_->alive = false;
    impl_->writer.request_stop();
    impl_->writeCv.notify_all();
    if (impl_->writer.joinable()) {
        CancelSynchronousIo(impl_->writer.native_handle());
        impl_->writer.join();
    }
    if (impl_->reader.joinable()) {
        CancelSynchronousIo(impl_->reader.native_handle());
        impl_->reader.join();
    }
    for (auto h : {impl_->process, impl_->input, impl_->output})
        if (h)
            CloseHandle(h);
    impl_->process = nullptr;
    impl_->input = nullptr;
    impl_->output = nullptr;
#else
    if (impl_->process > 0) {
        kill(impl_->process, SIGTERM);
        waitpid(impl_->process, nullptr, 0);
    }
    impl_->alive = false;
    impl_->writer.request_stop();
    impl_->writeCv.notify_all();
    if (impl_->writer.joinable())
        impl_->writer.join();
    if (impl_->reader.joinable())
        impl_->reader.join();
    if (impl_->input >= 0)
        ::close(impl_->input);
    if (impl_->output >= 0)
        ::close(impl_->output);
    impl_->process = -1;
    impl_->input = -1;
    impl_->output = -1;
#endif
    impl_->initialized = false;
    std::lock_guard lock(impl_->mutex);
    impl_->pending.clear();
    impl_->outgoing.clear();
    impl_->messages.clear();
}
bool LspClient::available() const { return impl_->alive; }
bool LspClient::ready() const { return impl_->initialized; }
std::string LspClient::status() const {
    std::lock_guard lock(impl_->mutex);
    return impl_->state;
}
std::uint64_t LspClient::request(std::string method, Json params) {
    auto id = impl_->nextId++;
    impl_->send(
        {{"jsonrpc", "2.0"}, {"id", id}, {"method", std::move(method)}, {"params", std::move(params)}});
    return id;
}
void LspClient::notify(std::string method, Json params) {
    impl_->send({{"jsonrpc", "2.0"}, {"method", std::move(method)}, {"params", std::move(params)}});
}
void LspClient::open(const fs::path &p, std::string_view text, int version) {
    notify("textDocument/didOpen", {{"textDocument",
                                     {{"uri", fileUri(p)},
                                      {"languageId", p.extension() == ".hlsl" ? "hlsl" : "slang"},
                                      {"version", version},
                                      {"text", text}}}});
}
void LspClient::change(const fs::path &p, std::string_view text, int version) {
    notify("textDocument/didChange", {{"textDocument", {{"uri", fileUri(p)}, {"version", version}}},
                                      {"contentChanges", Json::array({{{"text", text}}})}});
}
void LspClient::close(const fs::path &p) {
    notify("textDocument/didClose", {{"textDocument", {{"uri", fileUri(p)}}}});
}
std::vector<Json> LspClient::poll() {
    std::lock_guard lock(impl_->mutex);
    auto result = std::move(impl_->messages);
    impl_->messages.clear();
    return result;
}
std::vector<std::string> LspClient::builtinCompletions() {
    return {"sin",   "cos",        "normalize", "dot",         "cross",  "lerp",     "mix",
            "clamp", "smoothstep", "saturate",  "float2",      "float3", "float4",   "vec2",
            "vec3",  "vec4",       "iTime",     "iResolution", "uTint",  "uExposure"};
}
} // namespace CyShaderEditor
