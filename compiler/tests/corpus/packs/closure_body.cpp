template<class... Types>
int score(int value) {
    return (0 + ... + [value] {
        Types copy = Types(value);
        return int(copy * 2);
    }());
}

template<int... Deltas>
int sum(int value) {
    return (0 + ... + [value] { return Deltas + value; }());
}

int main() {
    if (score<>(7) || sum<>(2)) return 1;
    return score<int, unsigned, double>(5) + sum<1, 2, 3>(2);
}
