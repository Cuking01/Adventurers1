int main() {
    int index = 2;
    auto apply = [&](int n) {
        goto add;
        index = 100;
    add:
        int step = index + n;
        return step;
    };
    int amount = apply(4);
    goto add;
    amount = 0;
add:
    return amount * 10 + index;
}
