int main() {
    int out = 0;
    for (int i = 0; i < 20; ++i) {
        switch (i % 4) {
        case 0: out -= 3; break;
        case 1: continue;
        case 2: out += 2;
        default: out += i;
        }
        if (out > 45) break;
        out++;
    }
    int n = 4;
    do {
        if (--n == 2) continue;
        out = out * 2 - n;
    } while (n > 0);
    return out;
}
