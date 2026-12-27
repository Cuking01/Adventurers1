namespace battle {
template <class T> struct Rule;
template <class T> struct Rule<T*>;
constexpr int unit = 3;
} // namespace battle

template <> struct battle::Rule<int>;
template <> struct battle::Rule<int> {
    static constexpr int multiplier = unit + 1;
};
template <class V> struct battle::Rule<V*> {
    static constexpr int multiplier = unit + 2;
};

static_assert(battle::Rule<int>::multiplier == 4);
int main() {
    return battle::Rule<int*>::multiplier + battle::Rule<int>::multiplier;
}
