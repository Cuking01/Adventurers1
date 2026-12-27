int pick(int n) {
    int value = n;
    if (n < 0) goto negative;
    goto positive;
negative:
    value = -value;
positive:
finish:
    return value + 1;
}
int main() {
    return pick(6) * 10 + pick(-3);
}
