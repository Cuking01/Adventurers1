#include <expected>
#include <optional>
#include <utility>

struct Source {};
struct Read {
    int mode;
    Read(Source&) : mode(1) {}
    Read(const Source&) : mode(2) {}
    Read(Source&&) : mode(3) {}
    Read(const Source&&) : mode(4) {}
};

template <class T> int converted() {
    std::unexpected<Source> err(std::in_place);
    const auto& view = err;
    std::expected<T, Read> x(err);
    std::expected<T, Read> y(std::move(err));
    std::expected<T, Read> z(std::move(view));
    return x.error().mode * 100 + y.error().mode * 10 + z.error().mode;
}

int main() {
    std::optional<Source> src(std::in_place);
    const auto& view = src;
    std::optional<Read> x(src);
    std::optional<Read> y(std::move(src));
    std::optional<Read> z(std::move(view));
    int value = x->mode * 100 + y->mode * 10 + z->mode;
    if (value != converted<void>()) return -1;
    return value * 1000 + converted<int>();
}
