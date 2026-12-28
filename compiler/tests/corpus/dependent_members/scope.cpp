namespace game {
int bonus() {
    return 3;
}

template <class T> struct Policy {
    template <class U> int score(U x) const;
};
} // namespace game

template <class X> template <class V> int game::Policy<X>::score(V points) const {
    return int(points) + bonus();
}

int main() {
    return game::Policy<int>{}.score(4);
}
