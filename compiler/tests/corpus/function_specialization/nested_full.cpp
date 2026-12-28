template <class Team> struct Policy;
template <> struct Policy<int> {
    template <class T> int score(T n) const { return int(n) + 1; }
};
template <> int Policy<int>::score<double>(double n) const {
    return int(n) + 4;
}
int main() {
    return Policy<int>{}.score(2.5);
}
