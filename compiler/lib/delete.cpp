#include <new>

void operator delete(void* p) { __adv_heap::deallocate(p); }
