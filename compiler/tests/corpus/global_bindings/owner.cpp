#include <tuple>
int made, destroyed, calls;
struct Handle {
    int payload;
    explicit Handle(int n) : payload(n) { ++made; }
    Handle(const Handle&) = delete;
    ~Handle() { ++destroyed; }
};
namespace game {
struct Tag {
    int id;
};
template <std::size_t I> Handle get(Tag&& tag) {
    ++calls;
    return Handle(tag.id + int(I));
}
} // namespace game
namespace std {
template <> struct tuple_size<game::Tag> : integral_constant<size_t, 2> {};
template <size_t I> struct tuple_element<I, game::Tag> {
    using type = Handle;
};
} // namespace std
auto [first, second] = game::Tag{10};
int old = first.payload + second.payload;
int main() {
    if (made != 2 || calls != 2 || destroyed) return -1;
    first.payload += 4;
    return old + first.payload * 100 + second.payload;
}
