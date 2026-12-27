#include <algorithm>
#include <span>

constexpr int run() {
    int data[]{8, 5, 12, 4};
    std::span<int> scores(data);
    auto row = scores.subspan(1, 3);
    std::sort(row.begin(), row.end());
    auto shift = [row](int n) {
        row.front() += n;
        return row.back();
    };
    auto last = shift(3);
    return data[0] * 100 + scores[1] * 10 + last;
}
static_assert(run() == 882);
int main() {
    return run();
}
