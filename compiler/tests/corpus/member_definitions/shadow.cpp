int bonus = 9;
template <class T> int score(T x) {
    return int(x) * 2;
}
struct Policy {
    int bonus = 5;
    template <class T> int score(T x);
};
template <class U> int Policy::score(U bonus) {
    return int(bonus) + this->bonus;
}
int main() {
    return Policy{}.score(4) + score(3);
}
