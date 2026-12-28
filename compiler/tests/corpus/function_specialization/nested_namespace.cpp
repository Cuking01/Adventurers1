namespace game {
template <class T> struct Team {};
template <class T> struct Policy {
    template <class U> int score(U n, Policy) const { return int(n) + 1; }
};
} // namespace game
template <> template <> int game::Policy<game::Team<int>>::score<double>(double n, Policy) const {
    return int(n) + 2;
}
int main() {
    game::Policy<game::Team<int>> policy;
    return policy.score(4.0, policy);
}
