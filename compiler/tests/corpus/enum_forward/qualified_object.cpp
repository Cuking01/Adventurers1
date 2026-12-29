namespace game {
enum class Choice;
}
enum class game::Choice : const int { cast = 42 } choice = game::Choice::cast;
int main() {
    return int(choice);
}
