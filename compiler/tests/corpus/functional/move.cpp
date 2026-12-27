#include <functional>
#include <utility>

struct Charge {
    int power;
    explicit Charge(int points) : power(points) {}
    Charge(const Charge&) = delete;
    Charge(Charge&& source) : power(source.power) { source.power = 0; }
};

int main() {
    Charge energy(13);
    auto use = [](Charge charge) { return charge.power * 2; };
    int power = std::invoke(use, std::move(energy));
    return power + energy.power;
}
