#include <initializer_list>
#include <optional>

struct Hits {
    int total = 0;
    explicit Hits(std::initializer_list<int> slots, int scale = 1) {
        for (int id : slots)
            total += scale * id;
    }
    Hits(const Hits&) = delete;
    Hits(Hits&&) = delete;
};

int main() {
#if REJECT_CASE == 1
    auto value = std::make_optional<Hits>({1, 3.0});
    return value->total;
#elif REJECT_CASE == 2
    std::optional<Hits> value;
    return value.emplace({}).total;
#elif REJECT_CASE == 3
    std::optional<Hits> value(std::in_place, {1, 2.0}, 4);
    return value->total;
#else
    std::optional<Hits> h(std::in_place, {1, 3}, 2);
    auto other = std::make_optional<Hits>({7, 4});
    int sum = h->total + other->total;
    auto& result = other.emplace({1, 2, 3}, 4);
    if (&result != &*other) return -1;
    auto empty = std::make_optional<Hits>(std::initializer_list<int>{});
    return sum * 100 + result.total + empty->total;
#endif
}
