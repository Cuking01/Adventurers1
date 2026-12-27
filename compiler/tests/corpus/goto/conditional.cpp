int main() {
    int step = 3, bonus = 9;
    auto select = [=](auto n) {
        int amount = n ? (int)step : 0;
        if (n < 0) goto skip;
        amount += n ? n > 4 ? 2 : bonus : 1;
    skip:
        return amount;
    };
    return select(step) + select(-bonus);
}
