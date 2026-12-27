#include <functional>

struct Meter {
    int value;
    int& add(int amount) {
        value += amount;
        return value;
    }
    int read(int scale) const { return value * scale; }
};
int main() {
    Meter live{3};
    auto add = std::bind_front(&Meter::add, std::ref(live));
    auto copied = std::bind_front(&Meter::read, live);
    auto observed = std::bind_front(&Meter::read, std::cref(live));
    auto field = std::bind_front(&Meter::value, &live);
    add(2) += 4;
    field() += 1;
    return copied(3) * 100 + observed(4) + live.value;
}
