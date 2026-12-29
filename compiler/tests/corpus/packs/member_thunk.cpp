#include <utility>

template<class R, class... A>
using Signature = R(A...);
template<class T> struct Count;
template<class R, class... A>
struct Count<Signature<R, A...>> {
    static constexpr unsigned value = sizeof...(A);
};

template<class R, class... A>
struct Ref {
    using Callback = R (*)(void*, A&&...);
    Callback callback;
    void* object;

    template<class F> static R thunk(void* state, A&&... args) {
        return (*static_cast<F*>(state))(std::forward<A>(args)...);
    }
    template<class F> Ref(F& f) : callback(&thunk<F>), object(&f) {}
    R run(A... args) { return callback(object, std::forward<A>(args)...); }
};

static_assert(Count<void()>::value == 0);
static_assert(Count<int(int, double)>::value == 2);
int main() {
    int amount = 17;
    auto get = [&]() { return amount; };
    auto update = [](int& value, int by) { return value += by; };
    Ref<int> first(get);
    Ref<int, int&, int> second(update);
    int old = first.run();
    return old + second.run(amount, 8);
}
