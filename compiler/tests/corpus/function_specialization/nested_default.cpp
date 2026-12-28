template <class T> struct Policy {
    template <class U> int score(U n, int bonus = 7) { return int(n) + bonus; }
};
template <> template <> int Policy<int>::score<double>(double n, int bonus) {
    return int(n) * bonus;
}
int main() {
    return Policy<int>{}.score(3.0);
}
