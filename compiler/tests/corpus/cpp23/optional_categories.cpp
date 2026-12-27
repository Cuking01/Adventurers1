#include <optional>
#include <utility>

struct Reader {
    int operator()(int&) const { return 1; }
    int operator()(const int&) const { return 2; }
    int operator()(int&&) const { return 3; }
    int operator()(const int&&) const { return 4; }
};

struct Factor {
    int operator()(int x) & { return x; }
    int operator()(int x) && { return x * 2; }
};

int main() {
    std::optional<int> value(6);
    const auto& view = value;
    auto accept = [](auto&& x) { return std::optional<int>(Reader{}(std::forward<decltype(x)>(x))); };
    int a = *value.transform(Reader{}) * 1000 + *view.transform(Reader{}) * 100 +
            *std::move(value).transform(Reader{}) * 10 + *std::move(view).transform(Reader{});
    int b = *value.and_then(accept) * 1000 + *view.and_then(accept) * 100 +
            *std::move(value).and_then(accept) * 10 + *std::move(view).and_then(accept);
    if (a != 1234 || b != a) return -1;
    Factor scale;
    return *value.transform(scale) * 100 + *value.transform(Factor{});
}
