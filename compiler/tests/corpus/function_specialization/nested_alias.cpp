template <class T> struct Policy {
    using Bonus = T;
    template <class U> int score(U x, Bonus bonus) { return int(x) + bonus; }
};
using Local = Policy<int>;
template <> template <> int Local::score<double>(double x, Bonus bonus) {
    return int(x) * bonus;
}
int main() {
    return Local{}.score(4.0, 3);
}
