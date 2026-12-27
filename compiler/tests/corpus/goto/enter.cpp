int main() {
    int n = 0, sum = 1;
    goto inside;
    while (++n < 3) {
        sum *= 2;
    inside:
        sum += 3;
    }
    return sum + n;
}
