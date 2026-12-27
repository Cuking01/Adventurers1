#include <bitset>
#include <cstddef>

// Native calls use valid positions. The CLI also invokes this entry with
// invalid positions and checks the script library's two trap codes.
int inspect(int mode, std::size_t pos) {
    std::bitset<65> flags(1);
    const auto& view = flags;
    if (mode == 0) return flags.test(pos);
    if (mode == 1) return view[pos];
    if (mode == 2) flags[pos] = true;
    if (mode == 3) flags.set(pos);
    if (mode == 4) flags.reset(pos);
    if (mode == 5) flags.flip(pos);
    if (mode == 6) return std::bitset<0>().test(pos);
    if (mode == 7) return flags.set(pos).to_ullong() > 1;
    return static_cast<int>(flags.count());
}

int main() {
    return inspect(0, 0) + inspect(1, 64) + inspect(2, 64) + inspect(3, 64) + inspect(4, 0) + inspect(5, 63) +
           inspect(7, 63);
}
