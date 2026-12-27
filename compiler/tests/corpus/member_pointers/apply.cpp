#include <tuple>
#include <type_traits>
struct Score {
    int n;
};
static_assert(!std::is_const_v<void(int)>);
int main() {
    Score s{5};
    auto args = std::tie(s);
    std::apply(&Score::n, args) += 7;
    return std::apply(&Score::n, std::make_tuple(&s));
}
