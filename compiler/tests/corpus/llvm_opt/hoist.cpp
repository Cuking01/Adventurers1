// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from SimplifyCFG/hoist-common-code.ll at llvmorg-18.1.8. See README.md.
int calls;
void observe(int n) { calls = 3 * calls + n; }
void common(int action, int* p) {
    switch (action) {
    case 1: *p = 1; observe(*p); return;
    case 2: *p = 1; observe(*p); return;
    default: *p = 1; observe(*p); return;
    }
}

void guarded(int action, int* p) {
    switch (action) {
    case 1: *p = 2; return;
    case 2: return;
    default: *p = 1; return;
    }
}

bool partial(int action, int x, int y) {
    switch (action) {
    case 1: return x != y;
    case 2: return x == y;
    default: return x == y;
    }
}

int main() {
    for (int i = -1; i <= 3; ++i) {
        int value = -1;
        int before = calls;
        common(i, &value);
        if (calls != before * 3 + 1 || value != 1) return __LINE__;
        value = 7;
        guarded(i, i == 2 ? nullptr : &value);
        if (value != (i == 1 ? 2 : i == 2 ? 7 : 1)) return __LINE__;
        if (partial(i, i, i) == (i == 1) || partial(i, i, i + 1) != (i == 1)) return __LINE__;
    }
    return 0;
}
