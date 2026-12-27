#include <utility>
#include <variant>

struct Pair {
    int first;
    int second;
};

int main() {
    using Choice = std::variant<int, Pair>;
    Choice a(Pair{4, 7});
    Choice b = a;
    Choice c = std::move(a);
    std::get<Pair>(b).first = 2;
    int saved = std::get<1>(c).first;
    c = 6;
    c = b;
    std::get<Pair>(c).second = 11;
    if (std::get<Pair>(b).second != 7) return -1;
    b = std::move(c);
    const Choice& read = b;
    a = read;
    return saved * 100 + std::get<Pair>(a).first * 10 + std::get<Pair>(a).second;
}
