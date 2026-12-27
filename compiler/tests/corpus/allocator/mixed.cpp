#define ADVCC_HEAP_CELLS 41
#include "heap.hpp"

int main() {
    unsigned* blocks[8] = {};
    unsigned lengths[8] = {};
    unsigned state = 17;
    int successful = 0;
    for (int step = 0; step < 96; ++step) {
        state = (state * 13 + 5) % 97;
        unsigned slot = state % 8;
        unsigned* data = blocks[slot];
        if (data) {
            for (unsigned j = 0; j < lengths[slot]; ++j)
                if (data[j] != slot * 100 + j) return -1;
            __adv_heap::deallocate(data);
            blocks[slot] = nullptr;
        } else {
            unsigned n = state % 11 + 1;
            unsigned largest = __adv_heap::largest_available();
            data = static_cast<unsigned*>(__adv_heap::allocate(n));
            if ((data != nullptr) != (n <= largest)) return -2;
            if (!data) continue;
            ++successful;
            for (unsigned j = 0; j < n; ++j) data[j] = slot * 100 + j;
            lengths[slot] = n;
            blocks[slot] = data;
        }
    }
    for (int i = 0; i < 8; ++i) __adv_heap::deallocate(blocks[i]);
    if (__adv_heap::largest_available() != 39 || __adv_heap::available() != 39) return -3;
    return successful;
}
