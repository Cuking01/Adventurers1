#include <type_traits>

struct Tag {
    int value;
    template <class T> Tag& operator=(const T&) = delete;
    Tag& operator=(int);
};
static_assert(std::is_copy_assignable_v<Tag>);
static_assert(std::is_move_assignable_v<Tag>);

constexpr int read() {
    Tag first{7}, second{8};
    second = first;
    return second.value;
}
static_assert(read() == 7);
int main() {
    return read();
}
