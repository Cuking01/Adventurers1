#include <utility>
#if __has_include(<inplace_vector>)
#include <inplace_vector>
using std::inplace_vector;
#else
#include <vector>
template<class T, unsigned N> using inplace_vector = std::vector<T>;
#endif
int live;
struct Token {
    int value;
    explicit Token(int n) : value(n) { ++live; }
    Token(const Token&) = delete;
    Token(Token&& o) : value(o.value) { o.value = 0; ++live; }
    Token& operator=(Token&& o) { value = o.value; o.value = 0; return *this; }
    ~Token() { --live; }
};
int main() {
    int n = 0;
    {
        inplace_vector<Token, 5> a;
        a.emplace_back(5);
        a.emplace_back(2);
        a.emplace(a.begin(), 4);
        inplace_vector<Token, 5> b;
        b.emplace_back(1);
        a.swap(b);
        if (live != 4) return -1;
        b.erase(b.begin() + 1);
        inplace_vector<Token, 5> c(std::move(b));
        n = a.front().value * 100 + c.front().value * 10 + c.back().value;
    }
    return live ? -2 : n;
}
