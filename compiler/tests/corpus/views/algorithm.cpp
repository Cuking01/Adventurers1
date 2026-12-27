#include <algorithm>
#include <span>

int main() {
    int input[] = {2, 3, 5, 7, 11, 13};
    int output[] = {0, 0, 0, 0};
    std::span<int> src(input, 6);
    std::span<int> dst(output, 4);
    auto stop = std::copy_n(src.begin(), dst.size(), dst.begin());
    if (stop != dst.end() || !std::equal(dst.begin(), dst.end(), src.begin())) return -1;
    if (std::equal(dst.begin(), dst.end(), src.begin(), src.end())) return -2;
    auto tail = src.last(2);
    auto pos = std::swap_ranges(tail.begin(), tail.end(), dst.begin());
    if (*pos != 5) return -3;
    auto odd = [](int n) { return n % 2 != 0; };
    if (std::find_if_not(dst.begin(), dst.end(), odd) != dst.end()) return -4;
    auto same = [](int a, int b) { return a == b; };
    if (!std::equal(tail.begin(), tail.end(), src.begin(), src.begin() + 2, same)) return -5;
    if (!std::equal(tail.begin(), tail.end(), src.begin(), same)) return -6;
    return dst.front() * 10 + dst[1] + tail.back();
}
