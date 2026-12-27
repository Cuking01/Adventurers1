#define ADVCC_HEAP_CELLS 8
#include "heap.hpp"

int main() {
    auto first = static_cast<unsigned*>(__adv_heap::allocate(0));
    auto second = static_cast<unsigned*>(__adv_heap::allocate(1));
    auto third = static_cast<unsigned*>(__adv_heap::allocate(0));
    if (!first || !second || !third) return -1;
    if (__adv_heap::available() != 0 || __adv_heap::allocate(0)) return -2;
    *first = 1;
    *second = 2;
    *third = 3;
    if (*first != 1 || *second != 2) return -3;
    // The spare cell following the last allocation could not be split off.
    __adv_heap::deallocate(third);
    if (__adv_heap::available() != 2) return -4;
    void* pair = __adv_heap::allocate(2);
    if (pair != third) return -5;
    __adv_heap::deallocate(first);
    __adv_heap::deallocate(second);
    __adv_heap::deallocate(pair);
    return __adv_heap::largest_available();
}
