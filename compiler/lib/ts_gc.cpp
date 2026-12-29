// Private ABI of advtsc. This file is compiled by advcc in both header layouts.
// Every address crossing the ABI points to the first payload cell, never the header.
// The compact variant limits the *whole* address space, including descriptors.
#ifndef ADVTS_BITS
#error "missing ADVTS_BITS"
#endif
namespace {
constexpr unsigned bits = ADVTS_BITS;
constexpr unsigned maxField = (1u << bits) - 1;
constexpr unsigned header = bits / 16;
constexpr unsigned marked = 1;
constexpr unsigned freeBlock = 2;
constexpr unsigned padded = 4;
unsigned* roots = nullptr;
unsigned* heap = nullptr;
unsigned* end = nullptr;
unsigned* freeList = nullptr;
unsigned* pending = nullptr;

unsigned word(unsigned* p) {
    return reinterpret_cast<unsigned>(p);
}
unsigned* pointer(unsigned value) {
    return reinterpret_cast<unsigned*>(value);
}

// Header[0] holds the entire block size and a layout descriptor. The tail
// of a wide object or upper half of a compact one carries one intrusive link
// (free list or GC work list) and flags. Only the collector uses these bits.
unsigned size(unsigned* p) {
    return p[0] & maxField;
}
unsigned* layout(unsigned* p) {
    return pointer((p[0] >> bits) & maxField);
}
unsigned flags(unsigned* p) {
    return p[header - 1] >> (64 - bits);
}
unsigned* next(unsigned* p) {
    return pointer((p[header - 1] >> (64 - 2 * bits)) & maxField);
}
void state(unsigned* p, unsigned* link, unsigned value) {
    unsigned mask = bits == 16 ? 0xffffffffu : 0u;
    p[header - 1] = (p[header - 1] & mask) | (word(link) << (64 - 2 * bits)) | (value << (64 - bits));
}
void create(unsigned* p, unsigned n, unsigned* descriptor, unsigned* link, unsigned flag) {
    p[0] = n | (word(descriptor) << bits);
    state(p, link, flag);
}

void visit(unsigned addr) {
    // Null and non-heap constants (notably immutable strings) have no children.
    if (addr < word(heap) + header || addr >= word(end)) return;
    unsigned* p = pointer(addr - header);
    if (flags(p) & marked) return;
    state(p, pending, flags(p) | marked);
    pending = p;
}

void trace() {
    for (unsigned* r = roots; r; r = pointer(r[0]))
        for (unsigned i = 0; i < r[1]; ++i)
            visit(r[2 + i]);
    while (pending) {
        unsigned* p = pending;
        pending = next(p);
        unsigned* desc = layout(p);
        if (!desc) continue;
        // A layout consists of stride, reference count, then reference
        // offsets. The same descriptor works for one object or a flat array.
        unsigned stride = desc[0], count = desc[1];
        unsigned payload = size(p) - header - ((flags(p) & padded) != 0 ? 1u : 0u);
        for (unsigned i = 0; i < payload; i += stride)
            for (unsigned j = 0; j < count; ++j)
                visit(p[header + i + desc[2 + j]]);
    }
}

unsigned sweep() {
    freeList = nullptr;
    unsigned reclaimed = 0;
    unsigned* tail = nullptr;
    unsigned* p = heap;
    while (p < end) {
        if (flags(p) & marked) {
            state(p, nullptr, flags(p) & padded);
            p += size(p);
            continue;
        }
        // Coalesce dead and already-free neighbours. Even a one-cell tail
        // is not silently given to an array that has a known element stride.
        unsigned* begin = p;
        do {
            unsigned n = size(p);
            if (flags(p) != freeBlock) reclaimed += n;
            p += n;
        } while (p < end && !(flags(p) & marked));
        create(begin, word(p) - word(begin), nullptr, nullptr, freeBlock);
        if (tail)
            state(tail, begin, freeBlock);
        else
            freeList = begin;
        tail = begin;
    }
    return reclaimed;
}

unsigned* tryAllocate(unsigned payload, unsigned* descriptor) {
    unsigned need = header + payload;
    unsigned* previous = nullptr;
    for (unsigned* p = freeList; p; p = next(p)) {
        unsigned available = size(p);
        if (available >= need) {
            unsigned extra = available - need < header ? available - need : 0u;
            need += extra;
            unsigned* rest = next(p);
            if (available > need) {
                create(p + need, available - need, nullptr, rest, freeBlock);
                rest = p + need;
            }
            if (previous)
                state(previous, rest, freeBlock);
            else
                freeList = rest;
            create(p, need, descriptor, nullptr, extra ? padded : 0u);
            unsigned* value = p + header;
            for (unsigned i = 0; i < payload; ++i)
                value[i] = 0;
            return value;
        }
        previous = p;
    }
    return nullptr;
}

unsigned setup() {
    if (*pointer(2) > maxField + 1) __adv_trap(16);
    heap = pointer(*pointer(7));
    end = pointer(*pointer(8));
    unsigned n = word(end) - word(heap);
    if (n >= header) {
        create(heap, n, nullptr, nullptr, freeBlock);
        freeList = heap;
    } else
        end = heap;
    return n;
}
unsigned initialized = setup();
} // namespace

void __ts_push(unsigned* frame, unsigned count) {
    frame[0] = word(roots);
    frame[1] = count;
    for (unsigned i = 0; i < count; ++i)
        frame[2 + i] = 0;
    roots = frame;
}

void __ts_pop() {
    roots = pointer(roots[0]);
}

unsigned __ts_collect() {
    trace();
    return sweep();
}

unsigned* __ts_allocate(unsigned n, unsigned* descriptor) {
    if (n == 0) n = 1;
    if (n > maxField - header) __adv_trap(2);
    auto p = tryAllocate(n, descriptor);
    if (p) return p;
    __ts_collect();
    p = tryAllocate(n, descriptor);
    if (!p) __adv_trap(2);
    return p;
}

// The array handle is stable when growth allocates a new payload. Unused
// backing cells must contain zeroed references, including after a pop.
namespace {
unsigned arrayLayout[] = {3, 1, 2};
unsigned* buffer(unsigned length, unsigned stride, unsigned* layout) {
    if (length == 0) return nullptr;
    if (length > (maxField - header) / stride) __adv_trap(2);
    return __ts_allocate(length * stride, layout);
}
} // namespace

unsigned* __ts_array(unsigned length, unsigned stride, unsigned* layout) {
    unsigned frame[3];
    __ts_push(frame, 1);
    auto data = buffer(length, stride, layout);
    frame[2] = word(data);
    auto arr = __ts_allocate(3, arrayLayout);
    arr[0] = arr[1] = length;
    arr[2] = word(data);
    __ts_pop();
    return arr;
}

unsigned* __ts_append(unsigned* arr, unsigned stride, unsigned* layout) {
    unsigned n = arr[0];
    if (n == arr[1]) {
        unsigned cap = n < 2 ? n + 1 : n * 3u / 2u;
        auto data = buffer(cap, stride, layout);
        auto old = pointer(arr[2]);
        for (unsigned i = 0; i < n * stride; ++i)
            data[i] = old[i];
        arr[1] = cap;
        arr[2] = word(data);
    }
    arr[0] = n + 1;
    return pointer(arr[2]) + n * stride;
}
