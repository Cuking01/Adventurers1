namespace actor {
struct Hero {
    int n;
};
} // namespace actor
namespace helpers {
constexpr int score(actor::Hero h) {
    return h.n;
}
} // namespace helpers
namespace actor {
using helpers::score;
}
namespace baseline {
template <class T> constexpr int score(T) {
    return 1;
}
} // namespace baseline
template <class T> constexpr int run(T t) {
    using baseline::score;
    return score(t);
}
static_assert(run(actor::Hero{5}) == 5);
int main() {
    return run(actor::Hero{7});
}
