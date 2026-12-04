#include <CyShaderEditor/ParameterAnnotations.h>
#include <cmath>
#include <regex>
#include <set>
#include <sstream>
namespace CyShaderEditor {
std::map<std::string, ParameterAnnotation> parseParameterAnnotations(std::string_view source) {
    std::map<std::string, ParameterAnnotation> result;
    const std::regex declaration(
        R"((?:float|half|double|int|uint|bool|vec|ivec|uvec)[1-4]?(?:x[1-4])?\s+([A-Za-z_]\w*)\s*(?:[;=:{]|$))");
    const std::regex range(R"((?:@range|Range)\s*\(\s*([-+\d.eE]+)\s*,\s*([-+\d.eE]+)\s*\))",
                           std::regex::icase);
    const std::regex step(R"(@step\s*\(\s*([-+\d.eE]+)\s*\))", std::regex::icase);
    const std::regex color(R"(@color|\[Color\])", std::regex::icase);
    const std::regex commentName(R"(//\s*([A-Za-z_]\w*)\s+@)");
    std::istringstream lines{std::string(source)};
    std::string line, lastName, pending;
    while (std::getline(lines, line)) {
        std::smatch m;
        std::string name;
        for (auto it = std::sregex_iterator(line.begin(), line.end(), declaration);
             it != std::sregex_iterator(); ++it)
            name = (*it)[1].str();
        if (std::regex_search(line, m, commentName))
            name = m[1].str();
        auto metadata = pending + line;
        pending.clear();
        const bool annotated = std::regex_search(metadata, range) || std::regex_search(metadata, color) ||
                               std::regex_search(metadata, step);
        if (name.empty() && annotated) {
            if (line.find('[') != std::string::npos) {
                pending = metadata;
                continue;
            }
            name = lastName;
        }
        if (!name.empty()) {
            lastName = name;
            if (!annotated)
                continue;
            auto &a = result[name];
            if (std::regex_search(metadata, m, range)) {
                float low = std::stof(m[1].str()), high = std::stof(m[2].str());
                if (!std::isfinite(low) || !std::isfinite(high) || low > high)
                    throw std::invalid_argument("Invalid parameter range");
                a.minimum = low;
                a.maximum = high;
            }
            if (std::regex_search(metadata, m, step)) {
                float s = std::stof(m[1].str());
                if (!std::isfinite(s) || s <= 0)
                    throw std::invalid_argument("Invalid parameter step");
                a.step = s;
            }
            a.color = std::regex_search(metadata, color);
        }
    }
    return result;
}
std::string stripParameterAnnotations(std::string_view source) {
    const std::regex attr(R"(\[(?:Range\s*\([^\]\n]*\)|Color)\])", std::regex::icase);
    std::string result(source);
    for (auto it = std::sregex_iterator(result.begin(), result.end(), attr); it != std::sregex_iterator();
         ++it) {
        const auto pos = static_cast<std::size_t>(it->position());
        std::fill(result.begin() + static_cast<std::ptrdiff_t>(pos),
                  result.begin() + static_cast<std::ptrdiff_t>(pos + it->length()), ' ');
    }
    return result;
}
bool isBuiltin(std::string_view n) {
    static const std::set<std::string_view> names = {
        "uTime",       "iTime",     "uDeltaTime", "iTimeDelta", "uFrame",   "iFrame",    "uResolution",
        "iResolution", "uMouse",    "iMouse",     "uView",      "uProj",    "uViewProj", "uModel",
        "uCameraPos",  "uLightDir", "uRectSize",  "uHover",     "uPressed", "uDpiScale", "DispatchExtent"};
    return names.contains(n) || n.starts_with("Preshader");
}
} // namespace CyShaderEditor
