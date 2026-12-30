#include <type_traits>

template<class T> struct Team { T score; };
Team starter{13};
auto duplicate = Team{starter};
Team(int) -> Team<unsigned>;
Team ranked{16};
static_assert(std::is_same_v<decltype(starter), Team<int>>);
static_assert(std::is_same_v<decltype(duplicate), Team<int>>);
static_assert(std::is_same_v<decltype(ranked), Team<unsigned>>);

int main() {
    Team next{starter};
    static_assert(std::is_same_v<decltype(next), Team<int>>);
    return next.score + duplicate.score + ranked.score;
}
