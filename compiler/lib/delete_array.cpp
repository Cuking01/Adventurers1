#include <new>

void operator delete[](void* p) { ::operator delete(p); }
