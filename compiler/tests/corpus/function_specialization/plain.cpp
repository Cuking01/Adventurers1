template <class T> int score(T x) {
    return x.hp;
}
template <> int score<int>(int x) {
    return x + 20;
}
template <> int score(double x) {
    return int(x * 10);
}
struct Target {
    int hp;
};
int main() {
    return score(1) + score(2.5) + score<int>(6) + score(Target{8});
}
