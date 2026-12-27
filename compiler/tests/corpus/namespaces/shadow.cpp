constexpr int value = 8;
constexpr int read(int n) {
    return n + 1;
}
namespace library {
struct Point {
    int x;
};
} // namespace library
namespace zone {
namespace library {
struct Point {
    int y;
};
} // namespace library
inline namespace state {
constexpr int Value = 2;
}
constexpr int run() {
    int value = 3, read = 6;
    ::library::Point a{value};
    library::Point b{read};
    return ::read(::value) * 100 + a.x * 10 + b.y + Value;
}
} // namespace zone
static_assert(zone::run() == 938);
int main() {
    return zone::run();
}
