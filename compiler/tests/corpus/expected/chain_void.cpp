#include <expected>
#include <utility>

int main() {
    using Status = std::expected<void, int>;
    Status ready;
    Status failed(std::unexpect, 7);
    int called = 0;
    auto make = [&] {
        ++called;
        return std::expected<int, int>(5);
    };
    auto record = [&](int n) { called += n; };
    auto a = ready.and_then(make).transform(record);
    auto b = failed.and_then(make).transform(record);
    if (!a || b || b.error() != 7 || called != 6) return -1;
    auto notify = [&] { called *= 2; };
    auto recover = [&](int n) {
        called += n;
        return std::expected<void, bool>();
    };
    auto c = ready.transform(notify).or_else(recover);
    auto d = failed.transform(notify).or_else(recover);
    if (!c || !d || called != 19) return -2;
    auto scale = [](int n) { return n + 0.5; };
    const auto& view = failed;
    auto err = std::move(view).transform_error(scale);
    auto score = ready.transform([] { return 12; });
    if (err || err.error() != 7.5 || *score != 12) return -3;
    return called * 100 + *score;
}
