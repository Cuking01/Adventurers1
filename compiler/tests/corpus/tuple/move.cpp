#include <tuple>
#include <utility>

struct Charge {
    int n;
    explicit Charge(int initial) : n(initial) {}
    Charge(const Charge&) = delete;
    Charge(Charge&& source) : n(source.n) { source.n = 0; }
};

int main() {
    Charge start(7);
    auto data = std::make_tuple(std::move(start), 3);
    int product = std::apply([](Charge value, int weight) { return value.n * weight; }, std::move(data));
    return product + start.n + std::get<0>(data).n;
}
