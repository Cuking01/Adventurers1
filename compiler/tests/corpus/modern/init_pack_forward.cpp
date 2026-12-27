#include <utility>
struct Weight {
    int n;
    Weight(int v) : n(v) {}
    Weight(const Weight&) = delete;
    Weight(Weight&& w) : n(w.n) { w.n = 0; }
};
template <class... T> auto save(T&&... entries) {
    return [... scores = std::forward<T>(entries)]() { return (0 + ... + scores.n); };
}
int main() {
    Weight a{4};
    auto f = save(std::move(a), Weight{5});
    return f() + a.n;
}
