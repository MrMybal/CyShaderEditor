#pragma once
#include <map>
#include <optional>
#include <string>
#include <string_view>
namespace CyShaderEditor {
struct ParameterAnnotation {
    std::optional<float> minimum, maximum, step;
    bool color = false;
};
std::map<std::string, ParameterAnnotation> parseParameterAnnotations(std::string_view);
// Editor annotations are metadata; remove attributes unknown to shader
// frontends, preserving lines.
std::string stripParameterAnnotations(std::string_view);
bool isBuiltin(std::string_view);
} // namespace CyShaderEditor
