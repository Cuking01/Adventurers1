namespace Plans {
enum class Action;
enum struct Action : int;
using Kind = Action;
constexpr Kind first{6};
enum class Action { cast = 6, run = cast + 1 };
enum struct Action;
enum class Action : int;
} // namespace Plans

int score(Plans::Kind a) {
    return int(a) * int(Plans::Action::run);
}
int main() {
    return score(Plans::first);
}
