// Every path computes 3 * sum(1..32) + 32 * seed. Each decision owns the
// wrapper and runs its loop, so construction and destruction are charged.
#include <algorithm>
#include <functional>
#include <ranges>

int values[32];
int phase;
int score(int seed, int x) { return 3 * x + seed; }
template<class F>
int total(F& fn) {
    int sum = 0;
    for (int x : values) sum += fn(x);
    return sum;
}
int decide(int seed) {
    int op = phase++;
    if (!op) {
        for (int i = 0; i < 32; ++i) values[i] = i + 1;
        return 0;
    }
    auto apply = [seed](int x) { return 3 * x + seed; };
    int sum = 0;
    if (op == 1) {
        for (int x : values) sum += x * 3 + seed;
        return sum;
    }
    if (op == 2) return total(apply);
    if (op == 3) {
        auto bound = std::bind_front(score, seed);
        return total(bound);
    }
    if (op == 4) {
        std::function_ref<int(int)> fn(apply);
        return total(fn);
    }
    if (op == 5) {
        std::function<int(int)> fn(apply);
        return total(fn);
    }
    if (op == 6) {
        std::move_only_function<int(int)> fn(apply);
        return total(fn);
    }
    if (op == 7) {
        for (int n : values | std::views::transform(apply)) sum += n;
        return sum;
    }
    std::ranges::for_each(values, [&sum](int n) { sum += n; }, apply);
    return sum;
}
