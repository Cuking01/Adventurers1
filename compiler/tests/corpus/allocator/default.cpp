#include "heap.hpp"

int main() {
    const unsigned room = ADVCC_HEAP_CELLS - 2;
    __adv_heap::deallocate(nullptr);
    if (__adv_heap::available() != room || __adv_heap::largest_available() != room) return -1;
    if (__adv_heap::allocate(~0u) != nullptr || __adv_heap::allocate(room + 1) != nullptr) return -2;
    auto full = static_cast<unsigned*>(__adv_heap::allocate(room));
    if (!full || __adv_heap::allocate(0) || __adv_heap::available() != 0) return -3;
    full[0] = 7;
    full[room - 1] = 3;
    int result = full[0] * 10 + full[room - 1];
    __adv_heap::deallocate(full);
    if (__adv_heap::largest_available() != room) return -4;
    return result;
}
