#include <memory>
#include <type_traits>
#include <utility>

struct Counter {
    int* total;
    explicit Counter(int& n) : total(&n) { ++*total; }
    ~Counter() { --*total; }
};

template<class T> union Box {
    T object;
    int id;
    explicit Box(T value) : object(std::move(value)) {}
    Box(Box&& other) : object(std::move(other.object)) {}
    ~Box() { object.~T(); }
};

using Pointer = std::unique_ptr<Counter>;
static_assert(!std::is_copy_constructible_v<Box<Pointer>>);
static_assert(std::is_move_constructible_v<Box<Pointer>>);

int main() {
    int count = 0;
    {
        Box<Pointer> a{std::make_unique<Counter>(count)};
        Box<Pointer> b{std::move(a)};
        if (a.object || !b.object || count != 1) return 1;
    }
    return count == 0 ? 42 : 2;
}
