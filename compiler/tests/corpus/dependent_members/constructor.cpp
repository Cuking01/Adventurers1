template <class T> struct Policy {
    T points;
    int bonus;
    template <class U> Policy(U v);
};
template <class X> template <class V> Policy<X>::Policy(V x) : points{X(x)}, bonus(int(x) + 1) {}

int main() {
    Policy<int> a{4.5};
    return a.points + a.bonus;
}
