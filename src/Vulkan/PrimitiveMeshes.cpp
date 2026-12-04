#include "PrimitiveMeshes.h"
#include <cmath>
#include <numbers>
#include <sstream>
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
namespace CyShaderEditor {
static MeshVertex v(float x, float y, float z, float nx, float ny, float nz, float u, float w) {
    return {{x, y, z}, {nx, ny, nz}, {u, w}};
}
std::vector<MeshVertex> primitiveMesh(std::string_view kind) {
    std::vector<MeshVertex> vertices;
    const auto path = fs::path(kind);
    if (path.extension() == ".obj") {
        std::istringstream input(readText(path));
        std::string line;
        std::vector<std::array<float, 3>> positions, normals;
        std::vector<std::array<float, 2>> uvs;
        while (std::getline(input, line)) {
            std::istringstream s(line);
            std::string tag;
            s >> tag;
            if (tag == "v" || tag == "vn") {
                std::array<float, 3> p{};
                s >> p[0] >> p[1] >> p[2];
                (tag == "v" ? positions : normals).push_back(p);
            } else if (tag == "vt") {
                std::array<float, 2> uv{};
                s >> uv[0] >> uv[1];
                uvs.push_back(uv);
            } else if (tag == "f") {
                std::vector<MeshVertex> polygon;
                std::string token;
                while (s >> token) {
                    int indices[3] = {};
                    std::size_t offset = 0;
                    for (int i = 0; i < 3 && offset <= token.size(); ++i) {
                        auto end = token.find('/', offset);
                        auto part = token.substr(offset, end - offset);
                        if (!part.empty())
                            indices[i] = std::stoi(part);
                        if (end == std::string::npos)
                            break;
                        offset = end + 1;
                    }
                    auto index = [](int n, std::size_t size) {
                        const auto idx =
                            n > 0 ? static_cast<long long>(n - 1) : static_cast<long long>(size) + n;
                        if (idx < 0 || idx >= static_cast<long long>(size))
                            throw std::invalid_argument("OBJ index out of bounds");
                        return static_cast<std::size_t>(idx);
                    };
                    MeshVertex a{};
                    a.position = positions.at(index(indices[0], positions.size()));
                    a.normal = {0, 0, 1};
                    if (indices[1])
                        a.uv = uvs.at(index(indices[1], uvs.size()));
                    if (indices[2])
                        a.normal = normals.at(index(indices[2], normals.size()));
                    polygon.push_back(a);
                }
                for (std::size_t i = 1; i + 1 < polygon.size(); ++i) {
                    vertices.push_back(polygon[0]);
                    vertices.push_back(polygon[i]);
                    vertices.push_back(polygon[i + 1]);
                }
            }
        }
    } else if (path.extension() == ".glb" || path.extension() == ".gltf") {
        cgltf_options opt{};
        cgltf_data *raw = nullptr;
        if (cgltf_parse_file(&opt, path.string().c_str(), &raw) != cgltf_result_success)
            throw std::runtime_error("Invalid glTF mesh");
        std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
        if (cgltf_load_buffers(&opt, raw, path.string().c_str()) != cgltf_result_success ||
            cgltf_validate(raw) != cgltf_result_success)
            throw std::runtime_error("Cannot load glTF buffers");
        for (std::size_t m = 0; m < raw->meshes_count; ++m)
            for (std::size_t k = 0; k < raw->meshes[m].primitives_count; ++k) {
                const auto &p = raw->meshes[m].primitives[k];
                if (p.type != cgltf_primitive_type_triangles)
                    continue;
                const cgltf_accessor *pos = nullptr, *normal = nullptr, *uv = nullptr;
                for (std::size_t a = 0; a < p.attributes_count; ++a) {
                    const auto &at = p.attributes[a];
                    if (at.type == cgltf_attribute_type_position)
                        pos = at.data;
                    if (at.type == cgltf_attribute_type_normal)
                        normal = at.data;
                    if (at.type == cgltf_attribute_type_texcoord && at.index == 0)
                        uv = at.data;
                }
                if (!pos)
                    continue;
                const auto count = p.indices ? p.indices->count : pos->count;
                if (count > 3000000)
                    throw std::runtime_error("Mesh exceeds preview vertex budget");
                for (std::size_t i = 0; i < count; ++i) {
                    auto id = p.indices ? cgltf_accessor_read_index(p.indices, i) : i;
                    MeshVertex a{};
                    a.normal = {0, 0, 1};
                    cgltf_accessor_read_float(pos, id, a.position.data(), 3);
                    if (normal)
                        cgltf_accessor_read_float(normal, id, a.normal.data(), 3);
                    if (uv)
                        cgltf_accessor_read_float(uv, id, a.uv.data(), 2);
                    vertices.push_back(a);
                }
            }
    } else if (kind == "Plane") {
        vertices = {v(-1, -1, 0, 0, 0, 1, 0, 0), v(1, -1, 0, 0, 0, 1, 1, 0), v(1, 1, 0, 0, 0, 1, 1, 1),
                    v(-1, -1, 0, 0, 0, 1, 0, 0), v(1, 1, 0, 0, 0, 1, 1, 1),  v(-1, 1, 0, 0, 0, 1, 0, 1)};
    } else if (kind == "Cube") {
        const std::array<std::array<float, 3>, 8> p = {{{-0.7f, -0.7f, -0.7f},
                                                        {0.7f, -0.7f, -0.7f},
                                                        {0.7f, 0.7f, -0.7f},
                                                        {-0.7f, 0.7f, -0.7f},
                                                        {-0.7f, -0.7f, 0.7f},
                                                        {0.7f, -0.7f, 0.7f},
                                                        {0.7f, 0.7f, 0.7f},
                                                        {-0.7f, 0.7f, 0.7f}}};
        const int faces[6][4] = {{0, 3, 2, 1}, {4, 5, 6, 7}, {0, 4, 7, 3},
                                 {1, 2, 6, 5}, {3, 7, 6, 2}, {0, 1, 5, 4}};
        for (const auto &f : faces) {
            const auto a = p[f[0]], b = p[f[1]], c = p[f[2]];
            std::array<float, 3> n = {(b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1]),
                                      (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]),
                                      (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])};
            for (int i : {0, 1, 2, 0, 2, 3})
                vertices.push_back(
                    {p[f[i]], n, {static_cast<float>(i == 1 || i == 2), static_cast<float>(i >= 2)}});
        }
    } else {
        constexpr int columns = 64, rows = 32;
        constexpr float pi = std::numbers::pi_v<float>;
        auto point = [&](int x, int y) {
            float u = static_cast<float>(x) / columns, w = static_cast<float>(y) / rows, a = u * 2 * pi,
                  b = w * pi;
            if (kind == "Torus") {
                b = w * 2 * pi;
                const float r = 0.65f + 0.25f * std::cos(b);
                return v(r * std::cos(a), 0.25f * std::sin(b), r * std::sin(a), std::cos(a) * std::cos(b),
                         std::sin(b), std::sin(a) * std::cos(b), u, w);
            }
            float radius =
                kind == "ShaderBall" ? (0.9f - 0.06f * std::pow(std::abs(std::sin(b * 5)), 16.0f)) : 0.9f;
            return v(radius * std::sin(b) * std::cos(a), radius * std::cos(b),
                     radius * std::sin(b) * std::sin(a), std::sin(b) * std::cos(a), std::cos(b),
                     std::sin(b) * std::sin(a), u, w);
        };
        for (int y = 0; y < rows; ++y)
            for (int x = 0; x < columns; ++x) {
                vertices.push_back(point(x, y));
                vertices.push_back(point(x + 1, y));
                vertices.push_back(point(x + 1, y + 1));
                vertices.push_back(point(x, y));
                vertices.push_back(point(x + 1, y + 1));
                vertices.push_back(point(x, y + 1));
            }
    }
    if (vertices.empty())
        throw std::runtime_error("Mesh contains no triangles");
    if (path.has_extension()) {
        std::array<float, 3> lo = vertices[0].position, hi = lo;
        for (const auto &a : vertices)
            for (int i = 0; i < 3; ++i) {
                lo[i] = std::min(lo[i], a.position[i]);
                hi[i] = std::max(hi[i], a.position[i]);
            }
        auto scale = std::max({hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], 0.001f});
        for (auto &a : vertices)
            for (int i = 0; i < 3; ++i)
                a.position[i] = (a.position[i] - (lo[i] + hi[i]) * 0.5f) * 1.8f / scale;
    }
    return vertices;
}
} // namespace CyShaderEditor
