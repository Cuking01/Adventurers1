#pragma once
#include <adv/query.hpp>

namespace game {
enum class Status : unsigned { Stun, Silence, Blind, Wound, Stealth, Taunt, Unstoppable };
struct BuffInfo {
    unsigned kind, owner, source, stacks, expires, sign, strength;
};
struct Buff {
    unsigned id;
    bool valid() const { return *detail::one<unsigned>(sys::valid, id) != 0; }
    Result<BuffInfo> info() const {
        unsigned data[7] = {id};
        return detail::query<BuffInfo>(sys::buff, data, 7);
    }
    SysStatus getinfo(BuffInfo& out) const {
        unsigned data[7] = {id};
        return detail::read(sys::buff, data, 7, out);
    }
};
}
