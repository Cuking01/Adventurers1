#include <memory>
#include <set>
#include <unordered_set>

int main() {
    std::unordered_set<std::unique_ptr<int>> values;
    auto p = std::make_unique<int>(11);
    auto saved = p.get();
    auto r = values.insert(std::move(p));
    if (!r.second || p || r.first->get() != saved || !values.contains(*r.first)) return -1;
    if (std::hash<std::unique_ptr<int>>{}(*r.first) != std::hash<int*>{}(saved)) return -2;
    std::set<std::unique_ptr<int>> others;
    others.insert(std::make_unique<int>(17));
    others.insert(std::make_unique<int>(23));
    others.insert(nullptr);
    if (others.size() != 3) return -3;
    int sum = 0;
    for (const auto& item : others) if (item) sum += *item;
    return sum + **values.begin();
}
