using Read = const int& (*)(const int&);
using Edit = int& (*)(int&);
constexpr auto get = [](auto& x) -> decltype(auto) { return x; };
constexpr Read read = get;
constexpr Edit edit = get;
constexpr int run() {
    int n = 5;
    edit(n) += 4;
    return read(n);
}
static_assert(run() == 9);
int main() {
    Edit f = get;
    int n = 3;
    f(n) *= 2;
    return read(n) + run();
}
