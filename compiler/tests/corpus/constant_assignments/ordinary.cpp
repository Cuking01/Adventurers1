#include <utility>
struct Value {
    int n;
    constexpr Value(int x) : n(x) {}
    constexpr Value& operator=(const Value& source) {
        n = source.n + 1;
        return *this;
    }
    constexpr Value& operator=(Value&& source) {
        n = source.n + 2;
        return *this;
    }
};

constexpr int read() {
    Value source{3}, target{0};
    target = source;
    int saved = target.n;
    target = std::move(source);
    return saved * 10 + target.n;
}
static_assert(read() == 45);
int main() {
    return read();
}
