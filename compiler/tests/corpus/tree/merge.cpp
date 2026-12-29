#include <map>
#include <set>
#include <functional>

struct Rank {
    int value;
    explicit Rank(int n) : value(n) {}
    Rank(const Rank&) = delete;
    Rank(Rank&&) = delete;
};

int main() {
    std::map<int, Rank> dst;
    std::map<int, Rank, std::greater<int>> src;
    for (int i = 0; i < 15; ++i) src.try_emplace(i * 7 % 15, i);
    dst.try_emplace(5, 90);
    dst.try_emplace(10, 91);
    auto a = &src.at(2);
    auto b = &src.at(5);
    dst.merge(src);
    if (src.size() != 2 || dst.size() != 15 || &dst.at(2) != a || &src.at(5) != b) return -1;
    if (src.begin()->first != 10 || dst.at(5).value != 90 || dst.at(10).value != 91) return -2;
    int id = 0;
    for (auto& v : dst) if (v.first != id++) return -3;
    std::set<int> keep{1, 4}, extra{2, 3, 4};
    keep.merge(std::move(extra));
    if (extra.size() != 1 || !extra.contains(4) || keep.size() != 4) return -4;
    return dst.at(2).value + src.at(5).value;
}
