int calls = 0;

int probe(int value) {
    calls = calls + 1;
    return value;
}

int choose(int n) {
    if (probe(n) && probe(144 / n) > 0) return 1;
    if (probe(n) == 0 || probe(91 / n) < 0) return 2;
    return 3;
}

int main() {
    int x = choose(0);
    int y = choose(4);
    int z = choose(-2);
    return x + 10 * y + 100 * z + 1000 * calls;
}
