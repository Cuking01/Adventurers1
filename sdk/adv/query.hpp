#pragma once
#include <adv/protocol.hpp>
#include <bit>
#include <cstring>
#include <expected>

namespace game {
template<class T>
using Result = std::expected<T, SysStatus>;
inline constexpr unsigned none = ~0u;
inline constexpr unsigned enemy = 1u << 32;

struct UnitId {
    unsigned slot : 4 = 0;
    unsigned reserved0 : 28 = 0;
    unsigned side : 1 = 0;
    unsigned reserved1 : 31 = 0;
    unsigned raw() const {
        unsigned value;
        std::memcpy(&value, this, 1);
        return value;
    }
};
static_assert(sizeof(UnitId) == 1);

namespace detail {
template<class T>
SysStatus read(unsigned call, unsigned* data, unsigned size, T& out) {
    auto status = static_cast<SysStatus>(__builtin_sys(call, data, size));
    if (status == SysStatus::Success)
        std::memcpy(&out, data, sizeof(T));
    return status;
}
template<class T>
Result<T> query(unsigned call, unsigned* data, unsigned size) {
    T value{};
    auto status = read(call, data, size, value);
    if (status != SysStatus::Success) return std::unexpected<SysStatus>(status);
    return value;
}
template<class T>
Result<T> one(unsigned call, unsigned input) {
    return query<T>(call, &input, 1);
}
}
}
