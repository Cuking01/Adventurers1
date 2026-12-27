#include <initializer_list>

struct Skill {
    const char* name;
    int (*cost)(int);
};
constexpr int flat(int x) {
    return x + 2;
}
constexpr int scaled(int x) {
    return x * 3;
}
struct Policy {
    static constexpr std::initializer_list<Skill> skills = {{"snow", flat}, {"ice", scaled}};
};
constexpr auto list = Policy::skills;
static_assert(list.size() == 2 && list.begin()[0].name[1] == 'n');
static_assert(list.begin()[1].cost(4) == 12);
int main() {
    if (Policy::skills.begin() != list.begin()) return -1;
    return list.begin()[1].cost(7) * 1000 + list.begin()->cost(3) * 100 + list.begin()->name[0];
}
