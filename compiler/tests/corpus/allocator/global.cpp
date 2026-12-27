#define ADVCC_HEAP_CELLS 13
#include "heap.hpp"

unsigned* reserve() {
    auto data = static_cast<unsigned*>(__adv_heap::allocate(4));
    if (data) data[0] = 7;
    return data;
}

unsigned* cache = reserve();

int main() {
    if (!cache || __adv_heap::largest_available() != 6) return -1;
    auto scratch = static_cast<unsigned*>(__adv_heap::allocate(6));
    if (!scratch || __adv_heap::available() != 0) return -2;
    scratch[5] = 3;
    cache[0] += scratch[5];
    __adv_heap::deallocate(scratch);
    return cache[0];
}
