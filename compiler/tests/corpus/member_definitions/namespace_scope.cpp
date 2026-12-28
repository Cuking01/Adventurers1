namespace game {
int bonus() {
    return 7;
}
struct Policy {
    template <class T> int score(T x) const;
};
} // namespace game
template <class U> int game::Policy::score(U n) const {
    return int(n) + bonus();
}
int main() {
    return game::Policy{}.score(4);
}
