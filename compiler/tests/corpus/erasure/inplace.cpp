#include <functional>
#include <type_traits>
#include <utility>
struct Job {
    int count;
    explicit Job(int n) : count(n) {}
    Job(Job&&) = delete;
    Job(const Job&) = delete;
    int operator()() { return count++; }
};
int main() {
    using F = std::move_only_function<int()>;
    static_assert(!std::is_copy_constructible_v<F>);
    static_assert(!std::is_copy_assignable_v<F>);
    static_assert(!std::is_invocable_v<const F&>);
    F a(std::in_place_type<Job>, 9);
    auto c = std::move(a);
    F b;
    b = std::move(c);
    int x = b();
    return x + b();
}
