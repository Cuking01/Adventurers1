// Exercise the internal ABI directly, including cyclic references and stack
// frames whose only live reference is not visible in global storage.
void __ts_push(unsigned* frame, unsigned count);
void __ts_pop();
unsigned __ts_collect();
unsigned* __ts_allocate(unsigned size, unsigned* layout);

unsigned node[] = {2, 1, 1};
unsigned roots[3];
void init() {
    __ts_push(roots, 1);
}
int decide() {
    auto p = __ts_allocate(2, node);
    roots[2] = reinterpret_cast<unsigned>(p);
    auto q = __ts_allocate(2, node);
    p[1] = reinterpret_cast<unsigned>(q);
    q[1] = reinterpret_cast<unsigned>(p);
    p[0] = 3;
    q[0] = 4;
    if (__ts_collect() != 0) return -1;
    unsigned frame[3];
    __ts_push(frame, 1);
    frame[2] = reinterpret_cast<unsigned>(q);
    roots[2] = 0;
    if (__ts_collect() != 0) return -2;
    if (p[0] != 3 || q[0] != 4) return -3;
    __ts_pop();
    if (__ts_collect() < 6) return -4;
    if (__ts_collect() != 0) return -5;
    for (int i = 0; i < 40; ++i) {
        auto n = __ts_allocate(64, nullptr);
        if (n[0] != 0 || n[63] != 0) return -6;
        n[0] = n[63] = 42;
    }
    __ts_collect();
    return 42;
}
