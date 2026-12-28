#define TEAM_STORAGE array
#define HAS_STORAGE __has_include(<TEAM_STORAGE>)
#define HAS_HEADER(name) __has_include(<name>)
#define TEST(x) x

#if HAS_STORAGE && TEST(__has_include(<TEAM_STORAGE>)) && HAS_HEADER(TEAM_STORAGE)
#include <array>
#else
#error cannot resolve computed team storage header
#endif

int main() {
    std::array<int, 3> energy{4, 2, 8};
    return energy.front() * 10 + energy.back();
}
