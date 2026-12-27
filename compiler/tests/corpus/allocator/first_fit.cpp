#define ADVCC_HEAP_CELLS 32
#include "heap.hpp"

int main() {
    auto left = static_cast<unsigned*>(__adv_heap::allocate(5));
    auto between = static_cast<unsigned*>(__adv_heap::allocate(2));
    auto right = static_cast<unsigned*>(__adv_heap::allocate(3));
    auto fence = static_cast<unsigned*>(__adv_heap::allocate(1));
    if (!left || !between || !right || !fence) return -1;
    between[0] = 8;
    between[1] = 9;
    *fence = 7;
    __adv_heap::deallocate(left);
    __adv_heap::deallocate(right);
    // First fit must prefer the earlier five-cell gap over the exact fit.
    void* large = __adv_heap::allocate(3);
    void* small = __adv_heap::allocate(1);
    void* exact = __adv_heap::allocate(3);
    if (large != left || small != left + 4 || exact != right) return -2;
    int result = between[0] * 100 + between[1] * 10 + *fence;
    __adv_heap::deallocate(between);
    __adv_heap::deallocate(small);
    __adv_heap::deallocate(fence);
    __adv_heap::deallocate(exact);
    __adv_heap::deallocate(large);
    if (__adv_heap::largest_available() != 30) return -3;
    return result;
}
