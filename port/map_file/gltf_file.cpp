#include "gltf_file.hpp"

#include <algorithm>
#include <cmath>

#include "little_endian.hpp"
#include "png_read.hpp"

namespace port::map {
namespace {

constexpr std::size_t kMostValues = 16U << 20;

} // namespace

GltfMatrix operator*(const GltfMatrix &a, const GltfMatrix &b) {
    GltfMatrix out{};
    for (std::size_t column = 0; column < 4; column++) {
        for (std::size_t row = 0; row < 4; row++) {
            for (std::size_t i = 0; i < 4; i++) {
                out[column * 4 + row] += a[i * 4 + row] * b[column * 4 + i];
            }
        }
    }
    return out;
}

double determinant(const GltfMatrix &m) {
    return m[0] * (m[5] * m[10] - m[6] * m[9]) - m[4] * (m[1] * m[10] - m[2] * m[9]) + m[8] * (m[1] * m[6] - m[2] * m[5]);
}

GltfMatrix inverse(const GltfMatrix &m) {
    const double d = determinant(m);
    if (std::fabs(d) < 1e-30) {
        return kGltfStill;
    }
    // the turn's inverse by cofactors (column-major: m[c * 4 + r]), then the move back
    const auto at = [&m](int r, int c) { return m[static_cast<std::size_t>(c * 4 + r)]; };
    GltfMatrix out = kGltfStill;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            const int r1 = (c + 1) % 3, r2 = (c + 2) % 3, c1 = (r + 1) % 3, c2 = (r + 2) % 3;
            out[static_cast<std::size_t>(c * 4 + r)] = (at(r1, c1) * at(r2, c2) - at(r1, c2) * at(r2, c1)) / d;
        }
    }
    for (int r = 0; r < 3; r++) {
        double sum = 0;
        for (int c = 0; c < 3; c++) {
            sum += out[static_cast<std::size_t>(c * 4 + r)] * m[static_cast<std::size_t>(12 + c)];
        }
        out[static_cast<std::size_t>(12 + r)] = -sum;
    }
    return out;
}

const cJSON *json_get(const cJSON *object, const char *name) { return cJSON_GetObjectItemCaseSensitive(object, name); }

std::size_t json_number(const cJSON *object, const char *name, std::size_t otherwise) {
    const cJSON *item = json_get(object, name);
    return cJSON_IsNumber(item) && item->valuedouble >= 0 && item->valuedouble < 4294967296.0
               ? static_cast<std::size_t>(item->valuedouble) : otherwise;
}

template <std::size_t N> std::array<double, N> json_numbers(const cJSON *object, const char *name, std::array<double, N> otherwise) {
    const cJSON *item = json_get(object, name);
    if (!cJSON_IsArray(item) || cJSON_GetArraySize(item) != static_cast<int>(N)) {
        return otherwise;
    }
    std::array<double, N> out{};
    for (std::size_t i = 0; i < N; i++) {
        out[i] = cJSON_GetNumberValue(cJSON_GetArrayItem(item, static_cast<int>(i)));
        if (!std::isfinite(out[i])) {
            throw GltfWrong("a number that is none");
        }
    }
    return out;
}
template std::array<double, 3> json_numbers<3>(const cJSON *, const char *, std::array<double, 3>);
template std::array<double, 4> json_numbers<4>(const cJSON *, const char *, std::array<double, 4>);
template std::array<double, 16> json_numbers<16>(const cJSON *, const char *, std::array<double, 16>);

std::string json_text(const cJSON *object, const char *name) {
    const cJSON *item = json_get(object, name);
    return cJSON_IsString(item) ? item->valuestring : "";
}

GltfMatrix node_matrix(const cJSON *node) {
    if (json_get(node, "matrix") != nullptr) {
        return json_numbers<16>(node, "matrix", kGltfStill);
    }
    const auto [x, y, z, w] = json_numbers<4>(node, "rotation", {0, 0, 0, 1});
    const auto scale = json_numbers<3>(node, "scale", {1, 1, 1});
    const auto move = json_numbers<3>(node, "translation", {0, 0, 0});
    const GltfMatrix turn = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0,
                             2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0,
                             2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0,
                             move[0], move[1], move[2], 1};
    GltfMatrix out = turn;
    for (std::size_t column = 0; column < 3; column++) {
        for (std::size_t row = 0; row < 3; row++) {
            out[column * 4 + row] *= scale[column];
        }
    }
    return out;
}

std::array<float, 3> to_game(double x, double y, double z, double scale) {
    return {static_cast<float>(x * scale), static_cast<float>(-y * scale), static_cast<float>(-z * scale)};
}

std::uint8_t game_colour(double linear) {
    const double c = std::clamp(linear, 0.0, 1.0);
    return static_cast<std::uint8_t>(std::lround(255 * (c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1 / 2.4) - 0.055)));
}

GltfFile::GltfFile(std::span<const std::uint8_t> file) : root_(nullptr, cJSON_Delete) {
    constexpr std::uint32_t kMagic = 0x46546C67, kJson = 0x4E4F534A, kData = 0x004E4942;
    if (file.size() < 20 || get32(file, 0) != kMagic || get32(file, 4) != 2) {
        throw GltfWrong("not a binary glTF 2 file (.glb)");
    }
    for (std::size_t at = 12; file.size() - at >= 8;) {
        const std::size_t size = get32(file, at);
        if (size > file.size() - at - 8) {
            throw GltfWrong("cut short");
        }
        const Bytes chunk = file.subspan(at + 8, size);
        if (get32(file, at + 4) == kJson && !root_) {
            root_.reset(cJSON_ParseWithLength(reinterpret_cast<const char *>(chunk.data()), chunk.size()));
        } else if (get32(file, at + 4) == kData && data_.empty()) {
            data_ = chunk;
        }
        at += 8 + size;
    }
    if (!cJSON_IsObject(root_.get())) {
        throw GltfWrong("its JSON is damaged");
    }
}

const cJSON *GltfFile::item(const char *list, std::size_t index) const {
    const cJSON *found = index < 0x7FFFFFFF ? cJSON_GetArrayItem(json_get(root_.get(), list), static_cast<int>(index)) : nullptr;
    if (found == nullptr) {
        throw GltfWrong(std::string("it names one of its ") + list + " that is not there");
    }
    return found;
}

std::span<const std::uint8_t> GltfFile::view(std::size_t index, std::size_t *stride) const {
    const cJSON *one = item("bufferViews", index);
    const std::size_t at = json_number(one, "byteOffset", 0), size = json_number(one, "byteLength", 0);
    if (json_number(one, "buffer", 0) != 0 || at > data_.size() || size > data_.size() - at) {
        throw GltfWrong("its data is not all in the file");
    }
    if (stride != nullptr) {
        *stride = json_number(one, "byteStride", 0);
    }
    return data_.subspan(at, size);
}

std::vector<double> GltfFile::values(std::size_t index, std::size_t *width) const {
    constexpr int kByte = 5120, kUbyte = 5121, kShort = 5122, kUshort = 5123, kUint = 5125, kFloat = 5126;
    const cJSON *one = item("accessors", index);
    const std::string type = json_text(one, "type");
    *width = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : type == "MAT4" ? 16 : 0;
    const std::size_t count = json_number(one, "count", 0), component = json_number(one, "componentType", 0);
    const std::size_t size = component == kFloat || component == kUint    ? 4
                             : component == kShort || component == kUshort ? 2
                             : component == kByte || component == kUbyte   ? 1
                                                                           : 0;
    if (*width == 0 || size == 0 || count > kMostValues) {
        throw GltfWrong("numbers of a kind that is not read");
    }
    if (json_get(one, "sparse") != nullptr || json_get(one, "bufferView") == nullptr) {
        throw GltfWrong("sparse numbers, which are not read");
    }
    std::size_t stride = 0;
    const Bytes bytes = view(json_number(one, "bufferView", 0), &stride);
    const std::size_t offset = json_number(one, "byteOffset", 0), each = *width * size;
    stride = stride != 0 ? stride : each;
    if (count != 0 && (offset > bytes.size() || stride > bytes.size() || (count - 1) * stride + each > bytes.size() - offset)) {
        throw GltfWrong("its data is not all in the file");
    }
    const bool parts = cJSON_IsTrue(json_get(one, "normalized"));
    std::vector<double> out;
    out.reserve(count * *width);
    for (std::size_t i = 0; i < count; i++) {
        for (std::size_t k = 0; k < *width; k++) {
            const std::size_t at = offset + i * stride + k * size;
            switch (component) {
            case kFloat: out.push_back(get_float(bytes, at)); break;
            case kUint: out.push_back(get32(bytes, at)); break;
            case kUshort: out.push_back(get16(bytes, at) / (parts ? 65535.0 : 1.0)); break;
            case kShort: out.push_back(static_cast<std::int16_t>(get16(bytes, at)) / (parts ? 32767.0 : 1.0)); break;
            case kUbyte: out.push_back(bytes[at] / (parts ? 255.0 : 1.0)); break;
            default: out.push_back(static_cast<std::int8_t>(bytes[at]) / (parts ? 127.0 : 1.0)); break;
            }
            if (!std::isfinite(out.back())) {
                throw GltfWrong("a number that is none");
            }
        }
    }
    return out;
}

std::vector<Picture> GltfFile::pictures() const {
    std::vector<Picture> out;
    const cJSON *image = nullptr;
    cJSON_ArrayForEach(image, json_get(root_.get(), "images")) {
        const std::string named = json_text(image, "name");
        const std::string name = !named.empty() ? named : std::to_string(out.size());
        if (json_get(image, "bufferView") == nullptr) {
            throw GltfWrong("texture \"" + name + "\" is not in the file");
        }
        std::string error;
        auto picture = read_png(view(json_number(image, "bufferView", 0)), &error);
        if (!picture) {
            throw GltfWrong("texture \"" + name + "\" is " + error);
        }
        out.push_back(std::move(*picture));
    }
    return out;
}

} // namespace port::map
