constexpr int adjust(auto, int step = 4);
constexpr int (*fp)(int, int) = adjust;

constexpr int adjust(auto value, int amount) {
    return int(value) + amount;
}

static_assert(fp == &adjust<int>);
int main() {
    return adjust(2.5) + fp(3, 2);
}
