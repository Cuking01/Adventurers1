struct Locked {
    Locked() {}
    Locked(const Locked&) = delete;
};

int main() {
    Locked amount, count, part, first, index, factor;
    int offset = 5;
    auto read = [=](int factor) {
        int amount = factor + offset;
        if (int count = amount - 4) amount += count;
        for (int index = 0; index < 2; ++index)
            amount += index;
        int terms[] = {1, 4};
        for (int part : terms)
            amount += part;
        auto [first, second] = terms;
        return amount + first * second;
    };
    return read(3);
}
