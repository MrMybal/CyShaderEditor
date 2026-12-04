#pragma once
#include "Project.h"
#include <set>
namespace CyShaderEditor {
class FileWatcher {
  public:
    void watch(const fs::path &);
    std::vector<fs::path> poll();

  private:
    std::map<fs::path, fs::file_time_type> files_;
};
} // namespace CyShaderEditor
