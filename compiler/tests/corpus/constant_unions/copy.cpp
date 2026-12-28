union Same {
    int left, right;
};
constexpr Same example{11};
constexpr auto addressOnly = &example.right;
static_assert(addressOnly == &example.left);
union Value {
    int code;
    double ratio;
    int group[4];
};
struct State {
    int first;
    Value second;
    int last;
};
constexpr State initial{3, {7}, 12};
constexpr State make(int i) {
    State entry = initial;
    State dest{0, {1}, 2};
    dest = entry;
    dest.first += i;
    return dest;
}
constexpr State table[] = {make(0), make(2)};
constexpr int inspect(State v) {
    return v.first + v.second.code + v.last;
}
static_assert(inspect(table[1]) == 24 && inspect(table[0]) == 22);
constexpr const int* address = &table[1].second.code;
static_assert(*address == 7);
int main() {
    State chosen = table[1];
    chosen.second.code += 5;
    return inspect(chosen) + inspect(initial) + *address;
}
