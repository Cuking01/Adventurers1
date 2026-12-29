#include <any>
#include <utility>
#include <vector>

int live;
struct Large {
    int data[6];
    explicit Large(int x) { ++live; data[0] = x; }
    Large(const Large& other) : Large(other.data[0]) {}
    Large(Large&& other) : Large(other.data[0]) { other.data[0] = -1; }
    ~Large() { --live; }
};

int main() {
    {
        std::any a(std::in_place_type<Large>, 21);
        if (live != 1 || std::any_cast<Large&>(a).data[0] != 21) return -1;
        std::any b;
        b = a;
        auto p = std::any_cast<Large>(&b);
        if (!p || p == std::any_cast<Large>(&a) || live != 2) return -2;
        p->data[0] = 42;
        std::any c = std::move(b);
        if (std::any_cast<Large&>(c).data[0] != 42 || std::any_cast<Large&>(a).data[0] != 21) return -3;
        b.reset();
        a.reset();
        if (live != 1) return -4;
        Large final = std::any_cast<Large>(std::move(c));
        if (final.data[0] != 42 || std::any_cast<Large&>(c).data[0] != -1) return -5;
        c.reset();
        if (live != 1) return -6;
    }
    if (live) return -7;
    using V = std::vector<int>;
    auto a = std::make_any<V>({1, 2, 3});
    const auto& values = std::any_cast<const V&>(a);
    if (values.size() != 3 || values[1] != 2) return -8;
    auto& v = a.emplace<V>({4, 5, 6});
    v.push_back(36);
    return std::any_cast<V&>(a)[2] + v.back();
}
