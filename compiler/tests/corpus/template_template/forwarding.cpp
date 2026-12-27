template <class T> struct Single {};
template <class T> struct Another {};
template <template <class> class... Choices> struct Group {};
template <template <class> class... Selected> struct Forward {
    using type = Group<Selected...>;
};

template <template <class> class... Choices> constexpr int count(Group<Choices...>) {
    return sizeof...(Choices);
}
template <class... Types> struct List {};
template <template <class...> class Pack, class... Items> constexpr int length(Pack<Items...>) {
    return sizeof...(Items);
}

static_assert(count(Group<>{}) == 0);
static_assert(length(List<int, double>{}) == 2);
int main() {
    Forward<Single, Another, Single>::type group{};
    return count(group) + length(List<>{}) + length(List<int, char>{});
}
