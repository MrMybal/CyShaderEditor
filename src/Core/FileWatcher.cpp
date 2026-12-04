#include <CyShaderEditor/FileWatcher.h>
namespace CyShaderEditor {
static fs::file_time_type stamp(const fs::path &p) {
    std::error_code ec;
    auto t = fs::last_write_time(p, ec);
    return ec ? fs::file_time_type::min() : t;
}
void FileWatcher::watch(const fs::path &p) { files_[p] = stamp(p); }
std::vector<fs::path> FileWatcher::poll() {
    std::vector<fs::path> result;
    for (auto &[p, t] : files_) {
        auto now = stamp(p);
        if (now != t) {
            t = now;
            result.push_back(p);
        }
    }
    return result;
}
} // namespace CyShaderEditor
