int score(int value) {
    return value * 100;
}

int main() {
    auto score = [](int value) { return value + 3; };
    auto read = [=](int value) {
        int (*fn)(int) = score;
        return score(value) * 10 + fn(value);
    };
    return read(2);
}
