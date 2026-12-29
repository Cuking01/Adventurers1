#include <expected>
#include <utility>

namespace game {
struct Error {
    int id;
    explicit Error(int code) : id(code) {}
    Error(const Error&) = delete;
    Error& operator=(const Error&) = delete;
};

void swap(Error& x, Error& y) { std::swap(x.id, y.id); }
} // namespace game

int main() {
    std::unexpected<game::Error> a(std::in_place, 4), b(std::in_place, 2);
    a.swap(b);
    using std::swap;
    swap(a, b);
    return 10 * a.error().id + b.error().id;
}
