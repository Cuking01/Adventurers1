struct Base { int key; };
struct Derived : Base {};

constexpr int nested(int* const*) { return 12; }
constexpr int nested(const int* const*) { return 1; }

constexpr int select(Base* const&) { return 14; }
constexpr int select(const Base*&&) { return 2; }

constexpr int prefer(const Base*) { return 3; }
constexpr int prefer(Base* const&) { return 16; }

constexpr int test() {
    int n = 0;
    int* p = &n;
    Derived first{{5}}, second{{8}};
    Derived* ptr = &first;
    Base* const& snapshot = ptr;
    ptr = &second;
    // The derived-to-base pointer conversion creates a new pointer.
    if (snapshot->key != 5) return 4;
    return nested(&p) + select(ptr) + prefer(ptr);
}
static_assert(test() == 42);
int main() { return test(); }
