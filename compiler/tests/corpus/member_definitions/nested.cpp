struct Team {
    struct Policy {
        template <class T> int score(T n) const;
    };
};
template <class U> int Team::Policy::score(U n) const {
    return int(n) + 2;
}
int main() {
    return Team::Policy{}.score(4);
}
