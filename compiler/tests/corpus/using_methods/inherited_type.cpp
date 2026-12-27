struct State {
    using Count = int;
    Count n;
};
template <class Base> struct Policy : Base {
    using typename Base::Count;
    Count value(Count x) const { return this->n + x; }
};
int main() {
    Policy<State> p{{4}};
    return p.value(7);
}
