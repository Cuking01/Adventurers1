#include <utility>

struct Handle {
    int value;
    explicit Handle(int n) : value(n) {}
    Handle(const Handle&) = delete;
    Handle(Handle&& other) : value(other.value) { other.value = 0; }
    Handle& operator=(const Handle&) = delete;
    Handle& operator=(Handle&& other) {
        value = other.value;
        other.value = 0;
        return *this;
    }
};

int main() {
    Handle a(7), b(2);
    std::swap(a, b);
    auto items = std::make_pair(std::move(a), std::move(b));
    return items.first.value * 100 + items.second.value * 10 + a.value + b.value;
}
