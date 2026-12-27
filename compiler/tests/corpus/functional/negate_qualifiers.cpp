#include <functional>
#include <utility>

struct Check {
    bool operator()() & { return false; }
    bool operator()() const& { return true; }
    bool operator()() && { return true; }
    bool operator()() const&& { return false; }
};

int main() {
    auto predicate = std::not_fn(Check{});
    const auto& view = predicate;
    return 1000 * predicate() + 100 * view() + 10 * std::move(predicate)() + std::move(view)();
}
