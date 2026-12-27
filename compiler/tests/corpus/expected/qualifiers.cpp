#include <expected>
#include <utility>

int kind(int&) {
    return 1;
}
int kind(const int&) {
    return 2;
}
int kind(int&&) {
    return 3;
}
int kind(const int&&) {
    return 4;
}

template <class Failure> int error_types(Failure& f) {
    const auto& c = f;
    return kind(f.error()) * 1000 + kind(c.error()) * 100 + kind(std::move(f).error()) * 10 +
           kind(std::move(c).error());
}

int main() {
    std::expected<int, int> v(4);
    const auto& c = v;
    int by_value = kind(v.value()) * 1000 + kind(c.value()) * 100 + kind(std::move(v).value()) * 10 +
                   kind(std::move(c).value());
    int by_star = kind(*v) * 1000 + kind(*c) * 100 + kind(*std::move(v)) * 10 + kind(*std::move(c));
    if (by_value != 1234 || by_star != 1234) return -1;
    std::unexpected<int> reason(2);
    std::expected<int, int> missing(reason);
    std::expected<void, int> status(reason);
    if (error_types(missing) != 1234 || error_types(status) != 1234 || error_types(reason) != 1234) return -2;
    status.emplace();
    status.value();
    std::move(status).value();
    return missing.error_or(0) + status.error_or(7) + c.error_or(5);
}
