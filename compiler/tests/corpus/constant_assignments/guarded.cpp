#include <type_traits>

struct Badge {
    int id;
    template <class T> Badge& operator=(T&) = delete;
};

static_assert(std::is_copy_assignable_v<Badge>);
static_assert(!std::is_assignable_v<Badge&, Badge&>);
static_assert(!std::is_assignable_v<const Badge&, Badge&>);

constexpr int read() {
    const Badge first{4};
    Badge second{7};
    second = first;
    return second.id;
}

static_assert(read() == 4);
int main() {
    return read();
}
