template <class Team> struct Policy {
    template <class T> int operator()(T n) const { return int(n) + 1; }
};
template <> template <> int Policy<int>::operator()<double>(double n) const {
    return int(n) + 4;
}
int main() {
    return Policy<int>{}(6.0);
}
