#pragma once
#include "Project.h"
#include <atomic>
#include <deque>
#include <mutex>
#include <thread>
namespace CyShaderEditor {
class JsonRpcFramer {
  public:
    static std::string frame(std::string_view);
    std::vector<std::string> feed(std::string_view);

  private:
    std::string buffer_;
};
std::string fileUri(const fs::path &);
fs::path uriFile(std::string_view);
class LspClient {
  public:
    LspClient();
    ~LspClient();
    LspClient(const LspClient &) = delete;
    LspClient &operator=(const LspClient &) = delete;
    bool start(const fs::path &executable, const fs::path &root);
    void stop();
    bool available() const;
    bool ready() const;
    std::string status() const;
    std::uint64_t request(std::string method, Json params);
    void notify(std::string method, Json params);
    void open(const fs::path &, std::string_view text, int version = 1);
    void change(const fs::path &, std::string_view text, int version);
    void close(const fs::path &);
    std::vector<Json> poll();
    static std::vector<std::string> builtinCompletions();

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace CyShaderEditor
