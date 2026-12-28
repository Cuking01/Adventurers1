#include <tuple>
#include <type_traits>
#include <utility>

struct Token {
    int n;
    explicit Token(int value) : n(value) {}
    Token(const Token&) = delete;
    Token(Token&& source) : n(source.n) { source.n = 0; }
    Token& operator=(const Token&) = delete;
    Token& operator=(Token&& source) {
        n = source.n;
        source.n = 0;
        return *this;
    }
};
struct Reward {
    int n;
    Reward(Token&& token) : n(token.n) { token.n = 0; }
    Reward& operator=(Token&& token) {
        n = token.n;
        token.n = 0;
        return *this;
    }
};
struct ByCopy {
    int n;
    ByCopy(const Token& token) : n(token.n) {}
    ByCopy(Token&&) = delete;
};
struct Route {
    int path;
    Route(const int&) : path(1) {}
    Route(int&&) : path(2) {}
};
using Gift = std::pair<Token, int>;
using Bonus = std::pair<Reward, double>;
using Action = std::tuple<int, Token>;
using Grant = std::tuple<double, Reward>;

static_assert(std::is_convertible_v<Gift, Bonus> && !std::is_constructible_v<Bonus, Gift&>);
static_assert(!std::is_constructible_v<Bonus, const Gift&&>);
static_assert(std::is_assignable_v<Bonus&, Gift> && !std::is_assignable_v<Bonus&, Gift&>);
static_assert(std::is_convertible_v<Action, Grant> && !std::is_constructible_v<Grant, Action&>);
static_assert(std::is_assignable_v<Grant&, Action> && !std::is_assignable_v<Grant&, const Action&>);
static_assert(!std::is_constructible_v<Action, Action&> && !std::is_constructible_v<Action, const Action&&>);
static_assert(!std::is_copy_assignable_v<Action> && std::is_move_assignable_v<Action>);

int main() {
    // The second field disables unpacking the entire action as an rvalue.
    Action postponed{5, Token(2)};
    std::tuple<Route, ByCopy> kept(std::move(postponed));
    if (std::get<0>(kept).path != 1 || std::get<1>(kept).n != 2 || std::get<1>(postponed).n != 2)
        return -3;
    Gift a{Token(1), 2};
    Bonus bonus = std::move(a);
    if (a.first.n || bonus.first.n != 1) return -1;
    bonus = Gift{Token(3), 4};
    Action b{5, Token(6)};
    Grant grant = std::move(b);
    if (std::get<1>(b).n || std::get<1>(grant).n != 6) return -2;
    grant = Action{7, Token(8)};
    std::tuple<Reward, double> extra = Gift{Token(9), 10};
    return bonus.first.n + std::get<1>(grant).n + std::get<0>(extra).n;
}
