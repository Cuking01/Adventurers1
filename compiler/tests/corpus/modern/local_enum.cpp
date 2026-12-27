template <int N> constexpr int choose(bool attack) {
    enum class Key { idle = N, play = idle + 2 };
    auto action = attack ? Key::play : Key::idle;
    return int(action);
}
static_assert(choose<4>(true) == 6);
int main() {
    enum { first = 7, last = first + 2 };
    int sum = last;
    {
        enum Key { first = 13, next };
        Key k = next;
        sum += int(k);
    }
    return sum + first + choose<9>(true) + choose<2>(false);
}
