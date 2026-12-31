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
unsigned* top = nullptr;       // first unallocated cell beyond the last live block or hole
unsigned* highWater = nullptr; // largest top at the start of any sweep
unsigned* freeList = nullptr;
unsigned* pending = nullptr;
// Nearest live headers on either side of a point inside the used heap.
// These are VM addresses, with zero ordered before every valid header.
unsigned* pivot = nullptr;
unsigned* below = nullptr;
unsigned* above = nullptr;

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
void linkFree(unsigned* p, unsigned* link) {
    constexpr unsigned shift = 64 - 2 * bits;
    p[header - 1] = (p[header - 1] & ~(maxField << shift)) | ((word(link) & maxField) << shift);
}
void create(unsigned* p, unsigned n, unsigned* descriptor, unsigned* link, unsigned flag) {
    // Store every header cell once. Allocation never inherits list links.
    if constexpr (bits == 16) {
        p[0] = n | (word(descriptor) << 16) | (word(link) << 32) | (flag << 48);
    } else {
        p[0] = n | (word(descriptor) << 32);
        p[1] = word(link) | (flag << 32);
    }
}

void visit(unsigned addr) {
    // Null and non-heap constants (notably immutable strings) have no children.
    if (addr <= word(heap) + (header - 1) || addr >= word(top)) return;
    unsigned* p = pointer(addr - header);
    if (flags(p) & marked) return;
    if (p < pivot) {
        if (p > below) below = p;
    } else if (p < above) {
        above = p;
    }
    // Strings and raw scalar buffers have no outgoing references. Keep
    // them alive without adding a no-op entry to the traversal stack.
    if (!layout(p)) {
        p[header - 1] |= marked << (64 - bits);
        return;
    }
    // An unmarked allocated block has a zero link: create installs it
    // and sweep removes it. Preserve padding and install the mark once.
    p[header - 1] |= (word(pending) << (64 - 2 * bits)) | (marked << (64 - bits));
    pending = p;
}

void trace() {
    below = nullptr;
    above = top;
    pivot = pointer((word(heap) + word(top)) >> 1);
    for (unsigned* r = roots; r; r = pointer(r[0]))
        for (unsigned i = 0; i < r[1]; ++i)
            visit(r[2 + i]);
    while (pending) {
        unsigned* p = pending;
        pending = next(p);
        unsigned* desc = layout(p);
        // A layout consists of stride, reference count, then reference
        // offsets. The same descriptor works for one object or a flat array.
        unsigned stride = desc[0], count = desc[1];
        unsigned payload = size(p) - header;
        if (header == 2 && (flags(p) & padded)) --payload;
        if (count == 1) {
            for (unsigned i = desc[2]; i < payload; i += stride)
                visit(p[header + i]);
            continue;
        }
        for (unsigned i = 0; i < payload; i += stride)
            for (unsigned j = 0; j < count; ++j)
                visit(p[header + i + desc[2 + j]]);
    }
}

unsigned sweep() {
    // Only sweep can create a reusable hole or lower top. Remember the
    // whole old region here, including holes before the last live block.
    // Later, shorter sweeps must not forget an older dirty suffix.
    if (top > highWater) highWater = top;
    // Long-lived objects and recent temporaries often straddle a large
    // run of garbage. Without old holes, every word between the end of
    // the lower survivor and the upper header is newly reclaimable. Give
    // this run a single dead header and let the usual sweep count it.
    // A survivor crossing the pivot retains its full size and padding.
    if (!freeList) {
        auto first = heap;
        if (below) first = below + size(below);
        if (first < above)
            create(first, word(above) - word(first), nullptr, nullptr, 0);
    }
    freeList = nullptr;
    unsigned reclaimed = 0;
    unsigned* tail = nullptr;
    unsigned* p = heap;
    while (p < top) {
        if (flags(p) & marked) {
            // Remove the mark and intrusive link together. Only a wide
            // header can contain a padding cell after the payload.
            p[header - 1] &= bits == 16 ? 0xffffffffu : padded << (64 - bits);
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
        } while (p < top && !(flags(p) & marked));
        if (p == top) {
            top = begin;
            break;
        }
        create(begin, word(p) - word(begin), nullptr, nullptr, freeBlock);
        if (tail)
            linkFree(tail, begin);
        else
            freeList = begin;
        tail = begin;
    }
    return reclaimed;
}

unsigned* takeHole(unsigned need, unsigned* descriptor) {
    unsigned* previous = nullptr;
    unsigned* p = freeList;
    while (p && size(p) < need) {
        previous = p;
        p = next(p);
    }
    if (!p) return nullptr;
    unsigned available = size(p);
    unsigned extra = header == 2 && available - need == 1 ? 1u : 0u;
    need += extra;
    unsigned* rest = next(p);
    if (available > need) {
        create(p + need, available - need, nullptr, rest, freeBlock);
        rest = p + need;
    }
    if (previous)
        linkFree(previous, rest);
    else
        freeList = rest;
    create(p, need, descriptor, nullptr, extra * padded);
    return p;
}

// Keep the bulk loop's temporaries out of the allocation search frame.
// In unoptimized code the two frames together can exhaust a small VM stack.
void clearLarge(unsigned* value, unsigned payload) {
    unsigned used = word(highWater) - word(value);
    if (used > payload) used = payload;
    // Clear only complete groups, then the final 0..7 cells. A hole
    // may end immediately before another live object's header.
    unsigned bulk = used & ~7u;
    auto cursor = value;
    auto stop = value + bulk;
    while (cursor != stop) {
        // Store the endpoints first. A checked block write may
        // then replace the remaining stores without hiding a fault.
        cursor[0] = 0;
        cursor[1] = cursor[2] = cursor[3] =
            cursor[4] = cursor[5] = cursor[6] = cursor[7] = 0;
        cursor += 8;
    }
    for (unsigned i = bulk; i < used; ++i)
        value[i] = 0;
}

unsigned setup() {
    if (*pointer(2) > maxField + 1) __adv_trap(16);
    heap = pointer(*pointer(7));
    top = heap;
    highWater = heap;
    end = pointer(*pointer(8));
    unsigned n = word(end) - word(heap);
    if (n < header) end = heap;
    return n;
}
unsigned initialized = setup();
} // namespace

void __ts_push(unsigned* frame, unsigned count) {
    frame[0] = word(roots);
    frame[1] = count;
    // Short frames are common. Peel a pair without touching a slot
    // outside the frame, including for zero or one root.
    if (count >= 2) {
        frame[2] = frame[3] = 0;
        for (unsigned i = 2; i < count; ++i)
            frame[2 + i] = 0;
    } else if (count) {
        frame[2] = 0;
    }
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
    unsigned need = header + n;
    unsigned* p;
    bool collected = false;
    for (;;) {
        if (freeList) {
            p = takeHole(need, descriptor);
            if (p) break;
        }
        // The trailing free space has no header or list entry.
        p = top;
        unsigned available = word(end) - word(p);
        if (available >= need) {
            unsigned extra = header == 2 && available - need == 1 ? 1u : 0u;
            need += extra;
            top = p + need;
            create(p, need, descriptor, nullptr, extra * padded);
            break;
        }
        // Sweep can change both the interior holes and the frontier.
        // Retry the whole search once, keeping the common path in this frame.
        if (collected) __adv_trap(2);
        __ts_collect();
        collected = true;
    }
    auto value = p + header;
    // The VM clears new memory. Only cells below a previous sweep's
    // frontier can contain an old payload or header.
    if (value < highWater) {
        // A zero request was normalized above. Small objects cost less
        // to clear in full than to set up a bulk loop.
        if (n <= 4) {
            value[0] = 0;
            if (n > 1) value[1] = 0;
            if (n > 2) value[2] = 0;
            if (n > 3) value[3] = 0;
            return value;
        }
        clearLarge(value, n);
    }
    return value;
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
