#include <type_traits>

struct Code {
    int value;
    constexpr Code(int n) : value(n) {}
    Code& operator=(const Code&) = delete;
    template <class T> constexpr Code& operator=(T& source) {
        value = source.value + 5;
        return *this;
    }
};
static_assert(std::is_assignable_v<Code&, Code&>);
static_assert(!std::is_copy_assignable_v<Code>);

constexpr int read() {
    Code a{2}, b{1};
    Code& alias = (b = a);
    ++alias.value;
    return b.value;
}
static_assert(read() == 8);
int main() {
    return read();
}
