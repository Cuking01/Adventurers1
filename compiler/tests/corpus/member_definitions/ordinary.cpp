struct Policy {
    int bonus;
    template <class T> int score(T) const;
};
template <class Points> int Policy::score(Points x) const {
    return int(x) + bonus;
}
int main() {
    return Policy{3}.score(5.5);
}
