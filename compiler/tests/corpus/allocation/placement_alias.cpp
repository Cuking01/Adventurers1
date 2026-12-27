#ifndef __ADVCC__
#include <new>
#endif
int destroys;
struct Item {
    int value;
    Item(int x): value(x) {}
    ~Item() { ++destroys; }
};
template<class T> void end_lifetime(T* p) { p->~T(); }
int main() {
#ifdef __ADVCC__
    unsigned storage[sizeof(Item)];
#else
    alignas(Item) unsigned char storage[sizeof(Item)];
#endif
    Item* p = new (storage) Item(4);
    int n = p->value;
    end_lifetime(p);
    int* q = new (storage) int(7);
    n += *q;
    end_lifetime(q);
    return n + destroys;
}
