template <template <class> class T> struct Action {
    T<int> value;
};
namespace arena {
template <class T> struct Heal {
    T amount;
};
int score(Action<Heal> action) {
    return action.value.amount * 3;
}
} // namespace arena
int main() {
    Action<arena::Heal> action{{4}};
    return score(action);
}
