#include <cstddef>

#define JOIN(x, suffix) x##suffix
#define SPELL(x) #x
#define _tag unused_macro
constexpr int operator""_tag(unsigned long long n) {
    return int(n + 1);
}
constexpr int operator""_tag(const char*, std::size_t n) {
    return int(n);
}
constexpr int operator""_tag(char ch) {
    return ch;
}

static_assert(JOIN(9, _tag) == 10);
static_assert(JOIN('a', _tag) == 'a');
static_assert(JOIN(R"(abc)", _tag) == 3);
static_assert(sizeof(SPELL("ab"_tag)) == 9);
static_assert("a"_tag
              "bc" == 3 &&
              "de"_tag
              "f"_tag == 3);

int main() {
    return JOIN(42, _tag) + JOIN("hi", _tag) + '\n'_tag;
}
