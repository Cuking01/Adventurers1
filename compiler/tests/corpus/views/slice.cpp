#include <span>

void boost(std::span<int> values, int delta) {
    for (auto& n : values) n += delta;
}

int main() {
    int hp[] = {3, 6, 9, 12, 15};
    const std::span<int> all(hp, 5);
    boost(all.subspan(1, 3), 2);
    all.first(2).back() *= 2;
    all.last(2).front() -= 3;

    std::span<const int> live = all.subspan(1);
    auto tail = live.subspan(1);
    return live.front() * 100 + tail.front() * 10 + tail.back() + hp[3];
}
