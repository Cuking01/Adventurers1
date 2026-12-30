#pragma once
#include <adv/protocol.hpp>
#include <bit>
#include <string_view>
#include <type_traits>

namespace game {
namespace detail {
struct LogWriter {
    unsigned* words;
    unsigned capacity;
    unsigned cursor;
    unsigned index;

    template<class T>
    bool append(const T& item) {
        if (cursor >= capacity) return false;
        unsigned tag = 0;
        if constexpr (std::is_floating_point_v<T>) {
            tag = 3;
            words[cursor++] = std::bit_cast<unsigned>(item);
        } else if constexpr (std::is_enum_v<T>) {
            tag = std::is_signed_v<std::underlying_type_t<T>> ? 1 : 2;
            words[cursor++] = static_cast<unsigned>(item);
        } else if constexpr (std::is_integral_v<T>) {
            tag = std::is_signed_v<T> ? 1 : 2;
            words[cursor++] = static_cast<unsigned>(item);
        } else {
            std::string_view text = item;
            if (text.size() > capacity - cursor - 1) return false;
            words[cursor++] = text.size();
            for (char c : text) words[cursor++] = c;
        }
        words[1 + index / 32] |= tag << (2 * (index % 32));
        ++index;
        return true;
    }
};
}

// VM cells, including count, descriptors and inline Unicode scalars.
// Keep the default modest for the 512-cell stack. No heap or -lnew required.
template<unsigned Capacity = 128, class... T>
SysStatus debug(const T&... args) {
    static_assert(Capacity > 0 && Capacity <= 4096);
    constexpr unsigned count = sizeof...(args);
    constexpr unsigned header = 1 + (count + 31) / 32;
    if (header + count > Capacity) return SysStatus::BufferTooSmall;
    unsigned data[Capacity];
    data[0] = count;
    for (unsigned i = 1; i < header; ++i) data[i] = 0;
    detail::LogWriter writer{data, Capacity, header, 0};
    if (!(writer.append(args) && ...)) return SysStatus::BufferTooSmall;
    return static_cast<SysStatus>(__builtin_sys(sys::debug, data, writer.cursor));
}
}
