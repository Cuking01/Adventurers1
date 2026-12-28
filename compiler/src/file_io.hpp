#pragma once

#include <array>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace advcc::cli {
namespace fs = std::filesystem;
// Source names and include requests are UTF-8, even when the host uses
// wide paths. Keep native paths for all filesystem operations.
inline fs::path nativePath(std::string_view name) {
    return fs::path(std::u8string(name.begin(), name.end()));
}

inline std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

// Serialize to a fresh directory on the destination filesystem. Only replace
// an earlier file of the same type once all bytes have been written and the stream closed.
void save(const fs::path& path, std::string_view magic, auto write) {
    if (fs::is_symlink(path)) throw std::runtime_error("refusing symlink output");
    if (fs::exists(path)) {
        if (!fs::is_regular_file(path)) throw std::runtime_error("output is not a regular file");
        std::array<char, 4> header{};
        std::ifstream old(path, std::ios::binary);
        if (!old.read(header.data(), 4) || std::string_view(header.data(), 4) != magic)
            throw std::runtime_error("refusing to replace non-image output (wrong magic)");
    }
    auto staging = path;
    staging += ".tmp";
    if (!fs::create_directory(staging)) throw std::runtime_error("temporary output path already in use");
    const auto temp = staging / "data";
    try {
        std::ofstream out(temp, std::ios::binary);
        write(out);
        out.close();
        if (!out) throw std::runtime_error("binary output failed");
        fs::rename(temp, path);
    } catch (...) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        fs::remove(staging, ignored);
        throw;
    }
    fs::remove(staging);
}

inline auto loadBinary(const fs::path& path, auto read) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("cannot open " + utf8(path));
    try {
        auto value = read(input);
        value.name = utf8(path);
        return value;
    } catch (const std::exception& e) {
        throw std::runtime_error(utf8(path) + ": " + e.what());
    }
}
} // namespace advcc::cli
