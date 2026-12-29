struct Slot {
    const int& value;
};

int make(int seed) { return seed + 3; }

int read(int seed) {
    static const int& x = static_cast<const int&>(make(seed));
    static const int& y = static_cast<const int&>(double(make(seed + 1)));
    static Slot z{seed > 0 ? static_cast<const int&>(make(seed + 2)) : static_cast<const int&>(make(9))};
    return x + y + z.value;
}

int churn(int seed) {
    int values[20];
    for (int i = 0; i < 20; ++i) values[i] = seed + i;
    int total = 0;
    for (int i = 0; i < 20; ++i) total += values[i];
    return total;
}

int main() {
    int first = read(3);
    int second = read(churn(100));
    return first + second;
}
