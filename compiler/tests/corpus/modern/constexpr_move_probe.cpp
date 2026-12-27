#include <utility>
struct Score {
    int value;
};
struct Result {
    int data[2];
};
constexpr int rate(const Score& value) {
    return value.value;
}
constexpr Result rate(Score&& value) {
    return Result{{value.value, value.value + 1}};
}
constexpr int run() {
    Score candidate{3};
    int delta = sizeof(rate(std::move(candidate))) == sizeof(Result) ? 4 : 0;
    auto result = rate(std::move(candidate));
    return delta + result.data[1];
}
static_assert(run() == 8);
int main() {
    return run();
}
