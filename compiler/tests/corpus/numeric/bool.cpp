int predicates(int x, int y) {
    bool first = x < y;
    bool second = x != y;
    bool third = x && y;
    int v = first + 2 * second + 4 * third;
    return v + (x > y) + (x == y) + !y;
}
int main() {
    return predicates(0, 1) * 100 + predicates(2, 0) * 10 + predicates(4, 4);
}
