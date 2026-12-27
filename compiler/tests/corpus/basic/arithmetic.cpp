int weighted(int a, int b) {
    int strength = (a + b * 7) / 5;
    return strength * 13 + (a - b) % 11;
}

int main() {
    int first = weighted(-17, 23);
    int second = weighted(31, first);
    return first - 7 * second;
}
