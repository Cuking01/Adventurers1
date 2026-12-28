#include <utility>

struct Stage {
    int id;
    constexpr Stage(int i) : id(i) {}
    constexpr Stage(const Stage&) = default;
    template <class T> constexpr Stage(T&& source) : id(source.id + 5) {}
};

constexpr int run() {
    Stage base{3};
    Stage a(base);
    Stage b(std::move(base));
    const Stage& ref = base;
    Stage c = ref;
    return a.id + b.id + c.id;
}
static_assert(run() == 19);
int main() {
    return run();
}
