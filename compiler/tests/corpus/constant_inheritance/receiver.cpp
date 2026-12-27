struct Base {
    int n;
};
struct Leader {
    int hp;
};
struct Team : Leader, Base {
    int extra;
    constexpr int total(int bonus) const { return hp + n + bonus; }
};
using Read = int (Base::*)(int) const;
constexpr Read read = static_cast<Read>(&Team::total);
constexpr int Team::*owner = &Team::extra;
constexpr int Base::*field = static_cast<int Base::*>(owner);
constexpr int sum(const Base& view) {
    return (view.*read)(3);
}
constexpr Team data{{10}, {5}, 10};
static_assert(sum(data) == 18);
int main() {
    Team x{{4}, {7}, 4};
    Base* p = &x;
    p->*field += 3;
    return sum(*p) + p->*field;
}
