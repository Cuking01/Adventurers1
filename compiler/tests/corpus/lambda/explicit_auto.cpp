int main() {
    int bias = 4;
    auto sum = [bias](auto x, auto y) { return x + y + bias; };
    return sum.operator()<int>(3.25, 2) + int(sum(1.5, 2.5));
}
