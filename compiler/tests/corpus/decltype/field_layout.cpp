#include <type_traits>
#include <utility>

template<class V>
using Iterator = decltype(std::declval<V&>().begin());
template<class V> struct Window {
    using First = Iterator<V>;
    using Last = decltype(std::declval<V&>().end());
    First first{};
    Last last{};
};
struct Buffer {
    int* data;
    int* begin() { return data; }
    int* end() { return data + 2; }
};

int main() {
    int values[]{19, 23};
    Buffer input{values};
    Window<Buffer> window;
    static_assert(std::is_same_v<decltype(window.first), int*>);
    window.first = input.begin();
    window.last = input.end();
    return *window.first + *(window.last - 1);
}
