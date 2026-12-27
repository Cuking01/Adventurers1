int main() {
    int result = 0;
    for (int i = 6; int remaining = i; i = remaining - 1) {
        if (remaining == 5) continue;
        if (remaining == 3) --remaining;
        result = result * 10 + remaining;
    }
    int x = 3;
    for (; int step{x}; x -= step) {
        if (step == 2) break;
        step = 1;
    }
    return result + x;
}
