#include <new>
int trace = 0;
struct Prefix {
    int id = 4;
    ~Prefix() { trace = 10 * trace + id; }
};
struct Base { virtual ~Base() { trace = 10 * trace + 5; } };
struct Token { ~Token() { trace = 10 * trace + 6; } };
struct Derived : Prefix, Base { Token token; };

int main() {
    Base* ptr = new Derived;
    delete ptr;
#ifdef __ADVCC__
    if (__adv_heap::available() != ADVCC_HEAP_CELLS - 2) return -1;
#endif
    return trace;
}
