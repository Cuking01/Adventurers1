#include <vector>
#include <type_traits>
#if __has_include(<inplace_vector>)
#include <inplace_vector>
#endif

struct Token {
    int id;
    explicit Token(int i) : id(i) {}
    static int destroyed;
    ~Token() { destroyed += 1 << id; }
};
int Token::destroyed;
static_assert(!std::is_trivially_destructible_v<std::vector<int>>);
#if __has_include(<inplace_vector>)
static_assert(std::is_trivially_destructible_v<std::inplace_vector<int, 5>>);
static_assert(std::is_trivially_destructible_v<std::inplace_vector<Token, 0>>);
static_assert(!std::is_trivially_destructible_v<std::inplace_vector<Token, 5>>);
using Slots = std::inplace_vector<Token, 5>;
#else
using Slots = std::vector<Token>;
#endif
#ifdef __ADVCC__
static_assert(sizeof(std::inplace_vector<int, 5>) == 6);
static_assert(sizeof(std::vector<int>) == 3);
#endif

struct Node {
    int key;
    std::vector<Node> children;
};

int main() {
    {
        Slots items;
        items.reserve(5);
        for (int n = 1; n <= 5; ++n) items.emplace_back(n);
        // Removing a tail must not require a default constructor.
        if (std::erase_if(items, [](const Token& t) { return t.id > 3; }) != 2) return -1;
        if (Token::destroyed != 48) return -2;
        items.erase(items.begin() + 2, items.end());
        if (Token::destroyed != 56) return -3;
        items.clear();
        if (Token::destroyed != 62) return -4;
        items.emplace_back(6);
    }
    if (Token::destroyed != 126) return -5;
    Node root;
    root.children.emplace_back();
    root.children.back().key = 42;
    return root.children.front().key;
}
