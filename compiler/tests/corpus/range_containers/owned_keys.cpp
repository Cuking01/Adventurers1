#include <cstddef>
#include <iterator>
#include <map>
#include <memory>
#include <ranges>
#include <unordered_map>
#include <utility>

struct Key {
    int id;
    explicit Key(int i) : id(i) {}
    Key(const Key&) = delete;
    Key(Key&& from) : id(from.id) { from.id = -1; }
    bool operator<(const Key& other) const { return id < other.id; }
    bool operator==(const Key& other) const { return id == other.id; }
};
struct Hash {
    std::size_t operator()(const Key& key) const { return static_cast<std::size_t>(key.id); }
};
using Owner = std::unique_ptr<int>;
using Item = std::pair<Key, Owner>;

struct Unrelated {};
template<class M>
concept AcceptsUnrelated = requires(M& m, std::pair<Key, Unrelated> p) {
    m.insert(std::move(p));
};
static_assert(!AcceptsUnrelated<std::map<Key, Owner>>);
static_assert(!AcceptsUnrelated<std::unordered_map<Key, Owner, Hash>>);

template<class M>
int check(M& values) {
    auto a = values.insert(Item{Key(1), std::make_unique<int>(6)});
    if (!a.second || *a.first->second != 6) return -100;
    auto b = values.insert(values.cend(), Item{Key(2), std::make_unique<int>(7)});
    if (b->first.id != 2 || *b->second != 7) return -200;
    Item next[] = {Item{Key(3), std::make_unique<int>(8)}};
    auto first = std::make_move_iterator(next);
    auto last = std::make_move_iterator(next + 1);
#if defined(__ADV_CONTAINER_RANGES) || defined(__cpp_lib_containers_ranges)
    values.insert_range(std::ranges::subrange(first, last));
#else
    values.insert(first, last);
#endif
    if (values.size() != 3 || next[0].second || next[0].first.id != -1) return -300;
    return *values.at(Key(1)) + *values.at(Key(2)) + *values.at(Key(3));
}
int main() {
    std::map<Key, Owner> ordered;
    std::unordered_map<Key, Owner, Hash> hashed;
    return check(ordered) + check(hashed);
}
