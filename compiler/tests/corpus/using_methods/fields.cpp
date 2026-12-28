#include <type_traits>
struct First {
    int score = 3;
};
struct Extra {
    int shift = 9;
    int score = 7;
};
struct Rating : First, Extra {
    using Extra::score;
    constexpr int sum() const { return First::score + score; }
};
constexpr int Extra::*primary = &Rating::score;
constexpr int Rating::*adjusted = &Rating::score;
static_assert(std::is_same_v<decltype(&Rating::score), int Extra::*>);
static_assert(Rating{}.sum() == 10);
static_assert(Rating{}.*adjusted == 7);
static_assert(sizeof(Rating) == sizeof(First) + sizeof(Extra));
int main() {
    Rating value;
    value.score += 4;
    value.*primary += 2;
    return 100 * value.First::score + 10 * value.shift + value.*adjusted;
}
