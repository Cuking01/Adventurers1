template<class T, int N> struct Team {};
template<class T> struct Count { static constexpr int value = 0; };
template<class E, int N> struct Count<Team<E, N>> { static constexpr int value = N; };
template<class T, bool inverted> struct Order { static constexpr int sign = 1; };
template<class T> struct Order<T, true> { static constexpr int sign = -1; };
template<class T> inline constexpr int slots = Count<T>::value;
static_assert(slots<Team<double, 4>> == 4);
int main() {
    return slots<int> + slots<Team<int, 7>> * Order<double, true>::sign + Order<int, false>::sign;
}
