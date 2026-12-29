#include <memory>
#include <utility>
int events;
struct Base { virtual ~Base() { ++events; } virtual int f() { return 0; } };
struct Pad { int extra = 4; };
struct Child : Pad, Base {
    int f() override { return 20 + extra; }
    ~Child() override { events += 2; }
};
int main() {
    std::unique_ptr<Base> obj = std::make_unique<Child>();
    auto n = obj->f();
    obj = std::make_unique<Child>();
    if (events != 3) return -1;
    obj.reset();
    return events + n;
}
