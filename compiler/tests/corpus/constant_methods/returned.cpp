struct Data {
    int base;
    constexpr int get(int i) const { return i + base; }
};
template <auto Op> constexpr int apply(const Data& item) {
    return (item.*Op)(2);
}
constexpr auto selector() {
    return &Data::get;
}
constexpr auto select = selector();
constexpr Data x{11};
static_assert((x.*select)(22) == 33);
static_assert(apply<&Data::get>(x) == 13);
int main() {
    return (x.*selector())(20) + apply<&Data::get>(x);
}
