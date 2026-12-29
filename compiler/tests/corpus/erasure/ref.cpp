#include <functional>
struct Counter {
    int n;
    int operator()(int k) { return n += k; }
};
int plus1(int n) { return n + 1; }
#if defined(__ADV_HAS_FUNCTION_REF) || defined(__cpp_lib_function_ref)
using Fn = std::function_ref<int(int)>;
#else
// Model a borrowed receiver on hosts without C++26 function_ref.
using Fn = std::function<int(int)>;
#endif
int run(Fn fn, int x) { return fn(x); }
int main() {
    Counter c{4};
#if defined(__ADV_HAS_FUNCTION_REF) || defined(__cpp_lib_function_ref)
    Fn a(c);
#else
    Fn a(std::ref(c));
#endif
    Fn b = a;
    int x = a(6);
    int y = b(1);
    const auto sub = [](int n) { return n - 2; };
    return x + y + run(&plus1, 2) + run(sub, 7) + run([](int n) { return n * 2; }, 5);
}
