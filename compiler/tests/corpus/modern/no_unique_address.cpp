#include <type_traits>

struct Tag final {
    constexpr int id() const { return 7; }
};
struct Extra {};
struct Inner { [[no_unique_address]] Tag tag; };
template<class Policy>
struct Pair {
    int n;
    [[no_unique_address]] Policy policy;
    [[no_unique_address]] Extra extra;
};
struct Repeated {
    [[no_unique_address]] Inner a;
    [[no_unique_address]] Tag b;
    Tag other[2];
};
struct CompressedBase : Inner {
    [[no_unique_address]] Tag second;
    int n;
};
struct Payload { int n; };
template<class T> struct Compare {};
template<class T> struct Lazy {
    int value;
    [[no_unique_address]] Compare<T> compare;
};
struct WithMutable {
    int n;
    [[no_unique_address]] mutable Tag tag;
};

static_assert(sizeof(Pair<Tag>) == sizeof(int));
static_assert(sizeof(Pair<Inner>) == sizeof(int));
static_assert(sizeof(Pair<Payload>) == 2 * sizeof(int));
static_assert(sizeof(Lazy<int>) == sizeof(int));
static_assert(sizeof(Repeated) >= 4 * sizeof(Tag));
static_assert(std::is_empty_v<Inner>);
constexpr Pair<Inner> a{42, {{}}, {}};
constexpr Pair<Inner> b = a;
static_assert(a.n == 42 && b.n == 42);
constexpr WithMutable w{8, {}};
static_assert(w.n == 8);
constexpr Repeated repeated{};
static_assert(&repeated.a.tag != &repeated.b);
static_assert(&repeated.a.tag != &repeated.other[0]);
static_assert(&repeated.b != &repeated.other[1]);
constexpr int test() {
    Pair<Tag> p{42, Tag{}, {}};
    p.policy = Tag{};
    auto q = p;
    return q.n + q.policy.id();
}
static_assert(test() == 49);
int main() {
    Repeated r{};
    if (&r.a.tag == &r.b) return -1;
    for (int i = 0; i < 2; ++i)
        if (&r.other[i] == &r.b || &r.other[i] == &r.a.tag) return -2;
    CompressedBase d{};
    if (&d.tag == &d.second) return -3;
    Pair<Inner> p = a;
    p.policy = Inner{};
    return p.n + test();
}
