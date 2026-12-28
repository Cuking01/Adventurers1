#include <new>

void* operator new[](unsigned n) { return ::operator new(n); }
