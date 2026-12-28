#include <variant>

struct Counter {
    int value;
    int& operator()() { return value; }
};

int main() {
    Counter next{2};
    std::visit(next) += 4;
    std::visit([&] { ++next.value; });
    return std::visit(next);
}
