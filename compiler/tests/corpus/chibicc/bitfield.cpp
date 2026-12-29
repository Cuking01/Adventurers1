// Adapted from test/bitfield.c in rui314/chibicc (MIT, see LICENSE here).
// https://github.com/rui314/chibicc/blob/90d1f7f199cc55b13c7fdb5839d1409806633fdb/test/bitfield.c
// Named C++ aggregates with representable signed values. No byte ABI assumptions.
struct Seed {
    char a;
    int b : 5;
    int c : 10;
};
Seed initialized{1, 2, 3}, zero{};
struct Mixed {
    int a; // advcc has no short type, and this case only compares values.
    char b;
    signed c : 2;
    signed d : 3;
    signed e : 3;
};
struct Triple {
    int a : 10;
    int b : 10;
    int c : 10;
};
int main() {
    Mixed m{1, 2, -1, -4, -3};
    if (m.a != 1 || m.b != 2) return __LINE__;
    if (m.c != -1 || m.d != -4 || m.e != -3) return __LINE__;
    if (initialized.a != 1 || initialized.b != 2 || initialized.c != 3) return __LINE__;
    if (zero.a || zero.b || zero.c) return __LINE__;
    Triple post{1, 2, 3}, pre{1, 2, 3};
    if (post.a++ != 1 || post.b++ != 2 || post.c++ != 3) return __LINE__;
    if (++pre.a != 2 || ++pre.b != 3 || ++pre.c != 4) return __LINE__;
    if (post.a != pre.a || post.b != pre.b || post.c != pre.c) return __LINE__;
    return 0;
}
