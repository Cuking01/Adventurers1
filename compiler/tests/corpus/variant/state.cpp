#include <utility>
#include <variant>

struct Reader {
    int operator()(int&) const { return 1; }
    int operator()(const int&) const { return 2; }
    int operator()(int&&) const { return 3; }
    int operator()(const int&&) const { return 4; }
    int operator()(double) const { return -1; }
};

int main() {
    std::variant<int, double> v;
    const auto& view = v;
    if (std::get<int>(v)) return -1;
    return std::visit(Reader{}, v) * 1000 + std::visit(Reader{}, view) * 100 +
           std::visit(Reader{}, std::move(v)) * 10 + std::visit(Reader{}, std::move(view));
}
