int apply(int value) {
retry:
    if (value > 12) return value;
    value = value * 2 + 1;
    goto retry;
}
int main() {
    return apply(1);
}
