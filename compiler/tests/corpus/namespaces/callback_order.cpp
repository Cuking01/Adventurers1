namespace game {
template <class F> int run(F f) {
    return f(10);
}
int pick(int (*f)(int)) {
    return f(10);
}
} // namespace game

int score(int n) {
    return n;
}

int before() {
    return game::run(score) + game::run(&score);
}

int score(double) {
    return 1;
}

template <class T> int bonus(T value) {
    return value + 2;
}

int main() {
    return before() + game::pick(score) + game::run(bonus<int>);
}
