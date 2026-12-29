#include <memory>
struct Delete { void operator()(void* x){ delete static_cast<int*>(x); } };
int main() {
    std::unique_ptr<void, Delete> p(new int(42));
    return *static_cast<int*>(p.get());
}
