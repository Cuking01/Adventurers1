#define ADVCC_HEAP_CELLS 17
#include "heap.hpp"

int main() {
    void* first = __adv_heap::allocate(3);
    void* middle = __adv_heap::allocate(3);
    void* third = __adv_heap::allocate(3);
    auto last = static_cast<unsigned*>(__adv_heap::allocate(3));
    if (!first || !middle || !third || !last || __adv_heap::allocate(1)) return -1;
    last[0] = 5;
    last[2] = 8;
    __adv_heap::deallocate(first);
    __adv_heap::deallocate(third);
    if (__adv_heap::available() != 6 || __adv_heap::largest_available() != 3) return -2;
    if (__adv_heap::allocate(4)) return -3;
    __adv_heap::deallocate(middle);
    if (__adv_heap::available() != 11 || __adv_heap::largest_available() != 11) return -4;
    auto merged = static_cast<unsigned*>(__adv_heap::allocate(11));
    if (merged != first) return -5;
    merged[10] = 9;
    int result = last[0] * 100 + last[2] * 10 + merged[10];
    __adv_heap::deallocate(last);
    __adv_heap::deallocate(merged);
    if (__adv_heap::largest_available() != 15) return -6;
    return result;
}
