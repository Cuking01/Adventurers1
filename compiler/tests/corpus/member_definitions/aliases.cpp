struct Policy {
    using Key = int;
    template <class T> Key score(T x, Key n) const;
};
template <class U> Policy::Key Policy::score(U n, Policy::Key bonus) const {
    return int(n) + bonus;
}
int main() {
    return Policy{}.score(4, 3);
}
