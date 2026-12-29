#include <utility>

template<class Signature> struct Delegate;
template<class Result, class... Args> struct Delegate<Result(Args...)> {
    using Pointer = Result (*)(Args...);
    Pointer target;
    Result operator()(Args... args) const {
        return target(std::forward<Args>(args)...);
    }
    static constexpr unsigned arity = sizeof...(Args);
};

template<class Signature> struct Arity { static constexpr int count = -1; };
template<class R, class... A> struct Arity<R(*)(A...)> {
    static constexpr int count = sizeof...(A);
};
template<class R, class... A> struct Arity<R(&)(A...)> {
    static constexpr int count = sizeof...(A);
};

int sample() { return 5; }
int sum(int x, int y) { return x + y; }
int change(int& x, const int& y) { return x += y; }
int& identity(int& x) { return x; }
static_assert(Delegate<int()>::arity == 0);
static_assert(Delegate<int(int, int)>::arity == 2);
static_assert(Arity<int>::count == -1);
static_assert(Arity<decltype(&sum)>::count == 2);
static_assert(Arity<decltype((change))>::count == 2);
static_assert(Arity<decltype(&sample)>::count == 0);

int main() {
    Delegate<int()> value{sample};
    Delegate<int(int, int)> add{sum};
    Delegate<decltype(change)> update{change};
    Delegate<int&(int&)> get{identity};
    int x = value();
    update(x, add(17, 18));
    get(x) += 2;
    return x;
}
