#include <expected>

struct Plan {
    int slot;
    int score() const { return 10 + slot; }
};

int main() {
    using Result = std::expected<Plan, int>;
    Result ready = Plan{4};
    Result fail(std::unexpect, 3);
    int calls = 0;
    auto boost = [&](int value) {
        calls += 10;
        return std::expected<int, int>(value * 2);
    };
    auto recover = [&](int code) {
        ++calls;
        return std::expected<int, bool>(code + 2);
    };
    auto a = ready.transform(&Plan::score).and_then(boost).or_else(recover);
    auto b = fail.transform(&Plan::score).and_then(boost).or_else(recover);
    if (!a || *a != 28 || !b || *b != 5 || calls != 11) return -1;
    auto update = [](int n) { return n * 1.5; };
    auto ok = ready.transform_error(update);
    auto bad = fail.transform_error(update);
    if (!ok || ok->slot != 4 || bad || bad.error() != 4.5) return -2;
    return *a * 100 + *b * 10 + calls;
}
