#include <algorithm>

struct Slot {
    int id;
    int power;
};
struct Compare {
    bool operator()(const Slot& a, const Slot& b) const { return a.id > b.id; }
    bool operator()(int a, int b) const { return a > b; }
    bool operator()(const Slot& a, int id) const { return a.id > id; }
    bool operator()(int id, const Slot& b) const { return id > b.id; }
};

int main() {
    Slot crew[] = {{4, 6}, {3, 9}, {3, 1}, {0, 2}};
    int disabled[] = {3, 0};
    Slot out[4]{};
    Compare byId;
    if (!std::includes(crew, crew + 4, disabled, disabled + 2, byId)) return -1;
    auto end = std::set_intersection(crew, crew + 4, disabled, disabled + 2, out, byId);
    if (end != out + 2 || out[0].power != 9 || out[1].power != 2) return -2;
    end = std::set_difference(crew, crew + 4, disabled, disabled + 2, out, byId);
    if (end != out + 2 || out[0].power != 6 || out[1].power != 1) return -3;
    return out[0].power * 10 + out[1].power;
}
