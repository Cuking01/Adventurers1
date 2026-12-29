#include <unordered_map>
#include <unordered_set>
#include <memory>

struct Identity {
    std::size_t operator()(int k) const { return k; }
};
struct Salt {
    int shift;
    std::size_t operator()(int k) const { return (k + shift) % 3; }
};

int main() {
    std::unordered_map<int, std::unique_ptr<int>, Salt> dst(2, Salt{1}), src(2, Salt{2});
    for (int i = 0; i < 20; ++i) src.try_emplace(i, std::make_unique<int>(i + 5));
    dst.try_emplace(3, std::make_unique<int>(60));
    dst.try_emplace(6, std::make_unique<int>(90));
    auto* p = &src.at(12);
    dst.merge(src);
    if (dst.size() != 20 || src.size() != 2 || &dst.at(12) != p) return -1;
    for (int i = 0; i < 20; ++i)
        if (!dst.contains(i) || *dst.at(i) != (i == 3 ? 60 : (i == 6 ? 90 : i + 5))) return -2;
    if (*src.at(3) != 8 || *src.at(6) != 11) return -3;
    std::unordered_set<int, Salt> move(4, Salt{0});
    move.insert(6);
    move.insert(7);
    std::unordered_set<int, Identity> keep{7, 9};
    keep.merge(std::move(move));
    if (move.size() != 1 || !move.contains(7) || keep.size() != 3) return -4;
    return *dst.at(12) + *src.at(3);
}
