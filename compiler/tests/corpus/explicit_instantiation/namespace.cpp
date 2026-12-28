namespace game {
template <class T> struct Policy {
    template <class U> int score(U n) const { return int(n) + 1; }
};
} // namespace game
template int game::Policy<int>::score<double>(double) const;
int main() {
    return game::Policy<int>{}.score(4.0);
}
