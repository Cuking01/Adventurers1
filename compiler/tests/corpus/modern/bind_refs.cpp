#include <functional>

int& grow(int& value, int step) {
    value += step;
    return value;
}

struct Bump {
    int calls;
    int operator()(int value) {
        ++calls;
        return value * 2;
    }
};

int main() {
    int hp = 4;
    auto add = std::bind_front(grow, std::ref(hp));
    add(2) += 3;
    Bump b{0};
    auto count = std::bind_front(std::ref(b), hp);
    auto receives = std::bind_front([](std::reference_wrapper<int> x) { return x.get(); }, std::ref(hp));
    int previous = count();
    hp += 3;
    return b.calls * 100 + previous + receives();
}
