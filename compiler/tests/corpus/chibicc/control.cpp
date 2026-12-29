// Adapted from test/control.c in rui314/chibicc (MIT, see LICENSE here).
// https://github.com/rui314/chibicc/blob/90d1f7f199cc55b13c7fdb5839d1409806633fdb/test/control.c
// Standard C++ blocks in place of GNU statement expressions, no computed goto.
int cases(int n) {
    int i = 0;
    switch (n) {
        case 0: i = 5; break;
        case 1: i = 6; break;
        case 2: i = 7; break;
    }
    return i;
}
int main() {
    int i = 0, j = 0;
    for (; i < 10; i++) {
        for (;;) break;
        if (i == 3) break;
    }
    if (i != 3) return __LINE__;
    i = 0;
    while (1) {
        while (1) break;
        if (i++ == 3) break;
    }
    if (i != 4) return __LINE__;
    for (i = 0; i < 10; i++) {
        if (i > 5) continue;
        j++;
    }
    if (j != 6 || i != 10) return __LINE__;
    if (cases(0) != 5 || cases(1) != 6 || cases(2) != 7 || cases(3)) return __LINE__;
    i = 0;
    j = 0;
    do { j++; } while (i++ < 6);
    if (j != 7) return __LINE__;
    j = 0;
    for (double v = 10.0; v; v--, j++) {}
    if (j != 10) return __LINE__;
    double v = 10.0;
    j = 0;
    do j++; while (--v);
    if (j != 10) return __LINE__;
    return 0;
}
