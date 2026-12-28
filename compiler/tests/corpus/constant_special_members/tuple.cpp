#include <tuple>
#include <utility>

struct Probe {
    int n;
    constexpr Probe(int x) : n(x) {}
    constexpr Probe(Probe& other) : n(other.n + 1) {}
    constexpr Probe(const Probe& other) : n(other.n + 2) {}
};

constexpr int run() {
    std::tuple<Probe> source(5);
    std::tuple<Probe> copy(source);
    std::pair<Probe, int> pair(4, 2);
    auto second = pair;
    return std::get<0>(copy).n * 10 + second.first.n;
}
static_assert(run() == 76);
int main() {
    return run();
}
