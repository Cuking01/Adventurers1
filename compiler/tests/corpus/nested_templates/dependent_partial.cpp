namespace rules {
template <class Base> struct Attack {
    template <class Bonus> struct Scale;
};
} // namespace rules
template <class T> template <class U> struct rules::Attack<T>::Scale {
    T base;
    U bonus;
    int read() const { return int(base) + int(bonus); }
};
template <class Value> template <class Bonus> struct rules::Attack<Value>::Scale<Bonus*> {
    Value base;
    Bonus* bonus;
    int read() const { return int(base) + 2 * int(*bonus); }
};
int main() {
    int bonus = 6;
    rules::Attack<double>::Scale<int*> direct{4.5, &bonus};
    rules::Attack<int>::Scale<double> fixed{7, 3.5};
    return direct.read() * 10 + fixed.read();
}
