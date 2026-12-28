template <class Team> struct Policy {
    template <class U> int score(U n) const& { return int(n) + 1; }
};
template int Policy<int>::score<double>(double) const&;
int main() {
    Policy<int> team;
    return team.score(4.0);
}
