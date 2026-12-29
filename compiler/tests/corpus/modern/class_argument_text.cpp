#include <type_traits>
struct Code {
    char text[4];
    constexpr Code(const char (&s)[4]) : text{s[0], s[1], s[2], s[3]} {}
};
template<Code id> constexpr int score() { return id.text[2] - id.text[0]; }
template<Code id> struct Pick {};
constexpr Code direct{"abc"};
static_assert(std::is_same_v<Pick<direct>, Pick<Code{"abc"}>>);
static_assert(!std::is_same_v<Pick<direct>, Pick<Code{"axc"}>>);
static_assert(score<direct>() == 2);

int main() { return score<Code{"aaz"}>() + score<Code{"aar"}>(); }
