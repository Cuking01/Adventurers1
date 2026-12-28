template <int N, int M> struct Route {
    template <class T> struct Start;
    template <class T> struct End;
    static constexpr int code() { return N * 10 + M; }
};
template <int M, int N> template <class T> struct Route<M, N>::Start {
    T number = M;
};
template <int P, int Q> template <class T> struct Route<P, Q>::End {
    T number = Q;
};
constexpr Route<2, 4>::Start<int> first{};
constexpr Route<2, 4>::End<int> last{};
static_assert(first.number == 2 && last.number == 4 && Route<2, 4>::code() == 24);
int main() {
    return Route<7, 9>::Start<int>{}.number * 10 + Route<7, 9>::End<int>{}.number;
}
