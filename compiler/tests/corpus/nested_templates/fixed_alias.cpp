namespace actions {
template <class T> struct Attack {
    template <class U> struct Cost;
};
} // namespace actions
template <class Source> template <class Target> struct actions::Attack<Source>::Cost {
    static constexpr int value = 2;
};
using Front = actions::Attack<int>;
template <> template <> struct Front::Cost<bool> {
    static constexpr int value = 7;
};
static_assert(Front::Cost<bool>::value == 7);
int main() {
    return actions::Attack<int>::Cost<bool>::value * 10 + Front::Cost<int>::value;
}
