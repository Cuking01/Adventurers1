#include <adv/hero.hpp>
unsigned decide(unsigned side, unsigned slot) {
    if (__builtin_sys(game::sys::hp, nullptr, 0) != unsigned(game::SysStatus::BufferTooSmall)) return 0;
    unsigned invalid[2] = {~0u, 7};
    if (__builtin_sys(game::sys::hp, invalid, 2) != unsigned(game::SysStatus::InvalidUnit) || invalid[0] != ~0u || invalid[1] != 7) return 0;
    game::UnitId id{};
    id.side = side;
    id.slot = slot;
    id.reserved0 = slot >> 4;
    game::Hero hero(id);
    double v = -7;
    auto a = hero.hp();
    auto s = hero.gethp(v);
    if (!a) return a.error() == game::SysStatus::InvalidUnit && s == a.error() && v == -7 ? 2 : 0;
    if (s != game::SysStatus::Success || v != *a) return 0;
    auto m = hero.mp();
    if (!m || hero.getmp(v) != game::SysStatus::Success || *m != v) return 0;
    auto p = hero.ap();
    if (!p || hero.getap(v) != game::SysStatus::Success || *p != v) return 0;
    return *a == 42.5 && *m == 0 && *p == 3.5 ? 1 : 0;
}
