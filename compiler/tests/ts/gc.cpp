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

// Stress the intrusive mark stack with a deep, cyclic graph.
int chain() {
    unsigned* first = nullptr;
    for (unsigned i = 0; i < 512; ++i) {
        auto p = __ts_allocate(2, node);
        p[0] = i;
        p[1] = roots[2];
        roots[2] = reinterpret_cast<unsigned>(p);
        if (!first) first = p;
    }
    first[1] = roots[2];
    if (__ts_collect() != 0) return -1;
    unsigned* last = reinterpret_cast<unsigned*>(roots[2]);
    auto p = last;
    for (unsigned i = 512; i > 0; --i) {
        if (p[0] != i - 1) return -2;
        p = reinterpret_cast<unsigned*>(p[1]);
    }
    if (p != last) return -3;
    roots[2] = 0;
    return __ts_collect() >= 3 * 512 ? 42 : -4;
}

// Two nonadjacent holes. Skip the small one, split the large one, then
// consume the exact-size small block. After sweep, allocate the entire heap.
int fragments() {
    __ts_allocate(3, nullptr);
    unsigned header = __ts_collect() - 3;
    if (header != 1 && header != 2) return -1;
    unsigned frame[5];
    __ts_push(frame, 3);
    frame[2] = reinterpret_cast<unsigned>(__ts_allocate(1, nullptr));
    auto small = __ts_allocate(7, nullptr);
    frame[3] = reinterpret_cast<unsigned>(__ts_allocate(1, nullptr));
    auto large = __ts_allocate(13, nullptr);
    frame[4] = reinterpret_cast<unsigned>(__ts_allocate(1, nullptr));
    small[0] = large[1] = 42;
    if (__ts_collect() != 20 + header * 2) return -2;
    auto a = __ts_allocate(10, nullptr);
    auto b = __ts_allocate(7, nullptr);
    if (a != large || b != small || a[1] || b[0]) return -3;
    __ts_pop();
    __ts_collect();
    auto heap = *reinterpret_cast<unsigned*>(7);
    auto words = *reinterpret_cast<unsigned*>(8) - heap;
    // Leave a one-cell tail. Wide headers must account for padding.
    auto tail = __ts_allocate(words - header - 1, nullptr);
    roots[2] = reinterpret_cast<unsigned>(tail);
    if (roots[2] != heap + header || __ts_collect()) return -4;
    // This allocation crosses from reused storage (including interior
    // headers) into the untouched tail. Both portions must be zeroed.
    for (unsigned i = 0; i < words - header - 1; ++i) {
        if (tail[i]) return -6;
        tail[i] = i + 1;
    }
    roots[2] = 0;
    __ts_collect();
    auto all = __ts_allocate(words - header, nullptr);
    if (reinterpret_cast<unsigned>(all) != heap + header) return -5;
    for (unsigned i = 0; i < words - header; ++i)
        if (all[i]) return -7;
    __ts_collect();
    return 42;
}

// The free list has only a small hole and the heap has no unused tail.
// Retrying must search the newly coalesced list after one collection.
int retry() {
    __ts_allocate(1, nullptr);
    unsigned header = __ts_collect() - 1;
    unsigned words = *reinterpret_cast<unsigned*>(8) - *reinterpret_cast<unsigned*>(7);
    unsigned frame[3];
    __ts_push(frame, 1);
    auto small = __ts_allocate(3, nullptr);
    auto middle = __ts_allocate(5, nullptr);
    frame[2] = reinterpret_cast<unsigned>(middle);
    auto guard = __ts_allocate(words - 3 * header - 8, nullptr);
    roots[2] = reinterpret_cast<unsigned>(guard);
    small[0] = middle[4] = guard[0] = 77;
    if (__ts_collect() != header + 3) return -1;
    frame[2] = 0;
    auto joined = __ts_allocate(header + 8, nullptr);
    if (joined != small || guard[0] != 77) return -2;
    for (unsigned i = 0; i < header + 8; ++i)
        if (joined[i]) return -3;
    if (__ts_collect() != 2 * header + 8 || guard[0] != 77) return -4;
    roots[2] = 0;
    if (__ts_collect() != words - 2 * header - 8) return -5;
    __ts_pop();
    return 42;
}

// Reuse dirty holes of every size near the clearing loop's block boundaries.
// A one-cell remainder is a free header on gc16 and padding on gc32. Its
// stale contents must never keep another allocation alive.
unsigned dense[] = {1, 1, 0};
int recycled() {
    __ts_allocate(1, nullptr);
    unsigned header = __ts_collect() - 1;
    if (header != 1 && header != 2) return -1;
    unsigned frame[3];
    __ts_push(frame, 1);
    for (unsigned n = 1; n <= 33; ++n) {
        auto hole = __ts_allocate(n + 1, nullptr);
        auto guard = __ts_allocate(2, node);
        auto other = __ts_allocate(3, nullptr);
        roots[2] = reinterpret_cast<unsigned>(guard);
        guard[0] = n;
        guard[1] = roots[2];
        frame[2] = reinterpret_cast<unsigned>(other);
        for (unsigned i = 0; i < n; ++i)
            hole[i] = 100 + i;
        hole[n] = frame[2];
        if (__ts_collect() != header + n + 1) return -2;

        auto refs = __ts_allocate(n, dense);
        if (refs != hole) return -3;
        for (unsigned i = 0; i < n; ++i) {
            if (refs[i]) return -4;
            refs[i] = roots[2];
        }
        frame[2] = 0;
        roots[2] = reinterpret_cast<unsigned>(refs);
        if (__ts_collect() != header + 3) return -5;
        if (__ts_collect() != 0) return -6;
        if (guard[0] != n || guard[1] != reinterpret_cast<unsigned>(guard)) return -7;
        roots[2] = 0;
        if (__ts_collect() != n + 2 + 2 * header + (header == 2)) return -8;
    }
    __ts_pop();
    return 42;
}

// Keep the last raw payload alive only through an earlier object. The
// interior gap must coalesce, count once, and be clean on reuse.
int span() {
    __ts_allocate(1, nullptr);
    unsigned header = __ts_collect() - 1;
    auto head = __ts_allocate(2, node);
    roots[2] = reinterpret_cast<unsigned>(head);
    auto gap = __ts_allocate(4, nullptr);
    unsigned words = header + 4;
    for (unsigned i = 1; i <= 20; ++i) {
        unsigned n = i % 5 + 1;
        auto block = __ts_allocate(n, nullptr);
        block[n - 1] = i;
        words += header + n;
    }
    auto last = __ts_allocate(3, nullptr);
    last[2] = 77;
    head[1] = reinterpret_cast<unsigned>(last);
    if (__ts_collect() != words || __ts_collect() != 0 || last[2] != 77) return -1;
    // Split the gap and leave a pre-existing hole in the next dead run.
    auto part = __ts_allocate(4, nullptr);
    if (part != gap || __ts_collect() != header + 4 || __ts_collect() != 0) return -2;
    auto wide = __ts_allocate(words - header, nullptr);
    if (wide != gap || last[2] != 77) return -3;
    for (unsigned i = 0; i < words - header; ++i) {
        if (wide[i]) return -4;
        wide[i] = 200 + i;
    }
    // One large survivor now crosses the midpoint. Both neighbours die.
    roots[2] = reinterpret_cast<unsigned>(wide);
    if (__ts_collect() != 2 * header + 5 || __ts_collect() != 0) return -5;
    for (unsigned i = 0; i < words - header; ++i)
        if (wide[i] != 200 + i) return -6;
    roots[2] = 0;
    if (__ts_collect() != words || __ts_collect() != 0) return -7;
    return 42;
}

// A small sweep must not make the rest of a dirty suffix look unused again.
// Include the empty-request ABI and root frames with no spare payload cell.
int frontier() {
    unsigned frame[9];
    for (unsigned n = 0; n <= 6; ++n) {
        for (unsigned i = 0; i != 9; ++i) frame[i] = 123;
        __ts_push(frame, n);
        if (frame[1] != n || frame[2 + n] != 123) return -1;
        for (unsigned i = 0; i < n; ++i)
            if (frame[2 + i]) return -2;
        __ts_pop();
    }
    auto dirty = __ts_allocate(64, nullptr);
    for (unsigned i = 0; i < 64; ++i) dirty[i] = 10 + i;
    unsigned whole = __ts_collect();
    if (whole != 65 && whole != 66) return -3;
    for (unsigned n = 0; n <= 5; ++n) {
        auto value = __ts_allocate(n, nullptr);
        if (value != dirty) return -4;
        unsigned count = n ? n : 1;
        for (unsigned i = 0; i < count; ++i) {
            if (value[i]) return -5;
            value[i] = 123;
        }
        if (__ts_collect() != whole - 64 + count || __ts_collect()) return -6;
    }
    auto reused = __ts_allocate(65, nullptr);
    for (unsigned i = 0; i < 65; ++i)
        if (reused[i]) return -7;
    __ts_collect();
    return 42;
}
