#include <span>

int main() {
    int inputs[] = {5, 7, 9, 11};
    std::span<int, 4> scores(inputs);
    auto left = scores.first<2>();
    auto right = scores.last<2>();
    left.back() += right.front();
    auto middle = scores.subspan<1, 2>();
    auto tail = scores.subspan<2>();
    if (left.extent != 2 || middle.extent != 2 || tail.extent != 2) return -1;
    if (scores.subspan<4>().data() != scores.data() + scores.size()) return -2;
    std::span<const int> all = scores;
    if (all.subspan<1>().extent != std::dynamic_extent) return -3;
    if (all.first<0>().data() != all.data() || !all.last<0>().empty()) return -4;
    return middle.front() * 10 + tail.back();
}
