namespace game {
enum class Mode { wait = 1, defend = 4, strike = 9 };
using Alias = Mode;
} // namespace game
namespace action {
using enum game::Mode;
constexpr auto ready = defend;
} // namespace action
struct Brain {
    using enum game::Alias;
    static constexpr game::Mode choose(bool threatened) { return threatened ? defend : strike; }
};
int score(game::Mode value) {
    using enum game::Mode;
    switch (value) {
    case wait:
        return 7;
    case defend:
        return 11;
    case strike:
        return 19;
    }
    return 0;
}
static_assert(Brain::choose(true) == action::ready);
int main() {
    int wait = 30;
    int result = score(Brain::wait) + score(action::strike);
    {
        using enum game::Alias;
        result += score(wait);
    }
    return wait + result + score(Brain::choose(false));
}
