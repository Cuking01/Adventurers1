template<class A, class B> struct Same { static constexpr bool value = false; };
template<class T> struct Same<T, T> { static constexpr bool value = true; };
template<class T> struct Strip { using type = T; };
template<class T> struct Strip<T&> { using type = T; };
template<class T> struct Strip<T&&> { using type = T; };
template<class T> struct Strip<T*> { using type = T; };
template<class T> using plain = typename Strip<T>::type;
template<class T> struct Rule { static constexpr int rank = 1; };
template<class T> struct Rule<const T> { static constexpr int rank = 2; };
template<> struct Rule<const double> { static constexpr int rank = 3; };
static_assert(Same<plain<int&&>, int>::value);
static_assert(!Same<plain<const int*>, int>::value);
int main() {
    plain<double&> n = 5.0;
    return 1000 * int(n) + Rule<const double>::rank * 100 +
           Rule<int>::rank * 10 + Rule<const int>::rank;
}
