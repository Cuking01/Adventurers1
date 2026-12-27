struct Hero {
    int hp;
    constexpr auto field() {
        return [this]() -> int& { return hp; };
    }
    constexpr auto self() {
        return [this] { return this; };
    }
};
constexpr int run() {
    Hero tank{30};
    auto read = tank.field();
    read() -= 8;
    auto find = tank.self();
    return find() == &tank ? read() : 0;
}
static_assert(run() == 22);
int main() {
    return run();
}
