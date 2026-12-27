#define ADVCC_HEAP_CELLS 3
#include "heap.hpp"

int main() {
    void* first = __adv_heap::allocate(0);
    if (!first || __adv_heap::allocate(1) || __adv_heap::largest_available()) return -1;
    __adv_heap::deallocate(first);
    void* second = __adv_heap::allocate(1);
    if (first != second) return -2;
    __adv_heap::deallocate(second);
    return __adv_heap::available();
}
