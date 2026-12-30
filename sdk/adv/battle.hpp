#pragma once
#include <adv/query.hpp>

namespace game {
inline unsigned tick() { return *detail::one<unsigned>(sys::tick, 0); }
inline unsigned limit() { return *detail::one<unsigned>(sys::limit, 0); }
inline unsigned first() { return *detail::one<unsigned>(sys::first, 0); }
inline double seconds() { return double(tick()) / 40.; }
inline unsigned random64() { return *detail::one<unsigned>(sys::random, 0); }
inline Result<unsigned> count(unsigned side) { return detail::one<unsigned>(sys::count, side); }
struct Roster { unsigned size; unsigned ids[5]; };
inline Result<Roster> roster(unsigned side) {
    unsigned data[6] = {side};
    return detail::query<Roster>(sys::roster, data, 6);
}
}
