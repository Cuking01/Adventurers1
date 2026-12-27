constexpr int adjust(int bonus) {
    int value[2] = {3, 8};
    auto copied = [value](int i) { return value[i]; };
    auto update = [&value, bonus](int i) { value[i] += bonus; };
    update(1);
    return copied(1) * 10 + value[1];
}
static_assert(adjust(2) == 90);
int main() {
    return adjust(3);
}
