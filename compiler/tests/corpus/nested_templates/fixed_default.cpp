template <int TeamSize = 5> struct Team {
    template <int Count = TeamSize - 1> struct Line {
        static constexpr int value = TeamSize * Count;
    };
};
template <> template <> struct Team<>::Line<> {
    static constexpr int value = 12;
};
static_assert(Team<5>::Line<4>::value == 12);
int main() {
    return Team<>::Line<>::value + Team<6>::Line<>::value + Team<5>::Line<2>::value;
}
