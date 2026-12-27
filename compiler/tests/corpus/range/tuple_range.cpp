#include <tuple>
int uses;
auto score() {
    ++uses;
    return std::make_tuple(1, 3, 5);
}
int main() {
    auto&& [a, b, c] = score();
    std::tuple<int, int, int> data[] = {{3, 4, 5}, {5, 6, 7}};
    for (auto& [x, y, z] : data) {
        x += a;
        y += b;
        z += c;
    }
    int s = 0;
    for (const auto& [x, y, z] : data)
        s += x + 10 * y + 100 * z;
    return uses * 10000 + s;
}
