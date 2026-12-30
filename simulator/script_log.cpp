#include "script_log.hpp"
#include <adv/protocol.hpp>
#include <bit>
#include <charconv>
#include <stdexcept>

namespace adventure {
namespace {
void appendScalar(std::string& text, vm::Word c) {
    if (c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff)) c = 0xfffd;
    if (c < 0x80) {
        text.push_back(char(c));
        return;
    }
    const int count = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
    const unsigned prefix = count == 1 ? 0xc0 : count == 2 ? 0xe0 : 0xf0;
    text.push_back(char(prefix | (c >> (6 * count))));
    for (int i = count - 1; i >= 0; --i)
        text.push_back(char(0x80 | ((c >> (6 * i)) & 63)));
}

template<class T>
void appendNumber(std::string& text, T n) {
    char buffer[64];
    auto [end, ec] = std::to_chars(buffer, buffer + sizeof buffer, n);
    if (ec != std::errc{}) throw std::runtime_error("script log number formatting failed");
    text.append(buffer, end);
}
}

game::SysStatus parseScriptLog(std::span<const vm::Word> data, std::string* output) {
    using S = game::SysStatus;
    if (data.empty()) return S::BufferTooSmall;
    const auto n = data[0];
    if (n > data.size() || data.size() > 4096) return S::InvalidArgument;
    std::size_t pos = 1 + (n + 31) / 32;
    for (std::size_t i = 0; i < n; ++i) {
        if (pos >= data.size()) return S::BufferTooSmall;
        const auto tag = (data[1 + i / 32] >> (2 * (i % 32))) & 3;
        const auto value = data[pos++];
        if (tag == 0) {
            if (value > data.size() - pos) return S::BufferTooSmall;
            if (output)
                for (auto c : data.subspan(pos, value)) appendScalar(*output, c);
            pos += value;
        } else if (output) {
            if (tag == 1) appendNumber(*output, std::bit_cast<std::int64_t>(value));
            if (tag == 2) appendNumber(*output, value);
            if (tag == 3) appendNumber(*output, std::bit_cast<double>(value));
        }
    }
    return pos == data.size() ? S::Success : S::InvalidArgument;
}

std::string formatScriptLog(const ScriptLog& entry) {
    std::string message;
    if (parseScriptLog(entry.payload, &message) != game::SysStatus::Success)
        throw std::invalid_argument("invalid script log payload");
    return message;
}
}
