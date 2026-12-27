#define ADVCC_HEAP_CELLS 0
#include "heap.hpp"

int main() {
    if (__adv_heap::allocate(0) || __adv_heap::allocate(1)) return -1;
    __adv_heap::deallocate(nullptr);
    return __adv_heap::available() + __adv_heap::largest_available();
}
