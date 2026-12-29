#include <map>
#include <unordered_map>
#include <set>
#include <unordered_set>
#include <memory>

template<class M> int check() {
    M scores;
    auto a = scores.try_emplace(scores.end(), 2, new int(7));
    auto saved = std::make_unique<int>(15);
    auto b = scores.try_emplace(scores.begin(), 2, std::move(saved));
    if (a != b || !saved || *a->second != 7) return -1;
    int key = 4;
    auto c = scores.try_emplace(scores.end(), key, std::move(saved));
    if (saved || *c->second != 15) return -2;
    auto d = scores.insert_or_assign(scores.begin(), 2, std::make_unique<int>(3));
    auto e = scores.emplace_hint(d, 5, std::make_unique<int>(1));
    if (scores.size() != 3 || e->first != 5) return -3;
    return *scores.at(2) + *scores.at(4) + *scores.at(5);
}
int main() {
    std::set<int> ids;
    std::unordered_set<int> seen;
    ids.emplace_hint(ids.end(), 1);
    seen.emplace_hint(seen.begin(), 2);
    if (*ids.begin() + *seen.begin() != 3) return -10;
    return check<std::map<int, std::unique_ptr<int>>>() + check<std::unordered_map<int, std::unique_ptr<int>>>();
}
