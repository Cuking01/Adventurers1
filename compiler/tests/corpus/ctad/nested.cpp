template <class T> struct Team {
    template <class U> struct Slot {
        T team;
        U weight;
        Slot(T id, U n) : team(id), weight(n) {}
    };
};
int main() {
    Team<int>::Slot entry(5, 3.5);
    Team<int>::Slot copy(entry);
    return entry.team + int(copy.weight * 4);
}
