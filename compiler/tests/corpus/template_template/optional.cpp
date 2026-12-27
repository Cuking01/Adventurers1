#include <optional>
template <template <class> class Cell, class T> struct Pending {
    Cell<T> choice;
    T commit(T fallback) {
        T value = choice.value_or(fallback);
        choice.reset();
        return value;
    }
};
int main() {
    Pending<std::optional, int> turn{};
    turn.choice.emplace(9);
    int first = turn.commit(3);
    return first * 10 + turn.commit(3);
}
