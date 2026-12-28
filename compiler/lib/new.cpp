#include <new>

void* operator new(unsigned n) { return __adv_heap::allocate(n); }
