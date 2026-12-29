#include <algorithm>
#include <iterator>
#include <memory>
#include <vector>
int main() {
    std::unique_ptr<int> source[3];
    for (int i = 0; i < 3; ++i) source[i] = std::make_unique<int>(i + 5);
    std::unique_ptr<int> tmp[4];
    auto a = std::ranges::move_backward(source, tmp + 4);
    if (a.in != source + 3 || a.out != tmp + 1 || source[0] || tmp[0]) return -1;
    std::vector<std::unique_ptr<int>> out;
    auto b = std::ranges::move(tmp + 1, tmp + 4, std::back_inserter(out));
    if (b.in != tmp + 4 || tmp[1] || out.size() != 3) return -2;
    return *out[0] + *out[2];
}
