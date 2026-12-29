#include <memory>

// C++17 relational operators convert to the common pointer type, including
// the adjustment to a non-primary base. Test without allocating any object.
struct First { int a; };
struct Second { int b; };
struct Both : First, Second {};
struct Keep { void operator()(const Second*) const {} };

int main() {
    Both object{};
    std::unique_ptr<Both, Keep> whole(&object);
    std::unique_ptr<Second, Keep> base(&object);
    if (whole != base || whole < base || base < whole) return -1;
    return whole >= base && base >= whole ? 42 : -2;
}
