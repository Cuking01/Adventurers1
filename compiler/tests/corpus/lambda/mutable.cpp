int main() {
    int seed = 2;
    auto advance = [count = seed * 2](int step) mutable {
        count += step;
        return count;
    };
    seed = 0;
    int first = advance(1);
    auto copy = advance;
    int second = advance(3);
    int third = copy(2);
    return first * 100 + second * 10 + third;
}
