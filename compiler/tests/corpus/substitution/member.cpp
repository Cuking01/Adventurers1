#include <type_traits>
struct Weights {
    int scale;
    template <class T> typename std::enable_if<std::is_integral_v<T>, int>::type score(T x) const {
        return int(x) * scale;
    }
    int score(double x) const { return int(x * 10); }
};
int main() {
    Weights w{4};
    return w.score(2) + w.score(1.5);
}
