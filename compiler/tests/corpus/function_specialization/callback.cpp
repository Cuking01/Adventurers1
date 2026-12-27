namespace actions {
template <class T> int hit(T amount) {
    return 2 * int(amount);
}
template <> int hit<int>(int amount) {
    return 3 * amount;
}
} // namespace actions
int main() {
    int (*f)(int) = actions::hit<int>;
    int (*g)(double) = actions::hit;
    return f(4) + g(2.5);
}
