template <class T> struct Slot {
    T value;
};
template <template <class> class A = Slot, template <class> class B = A> struct Team {
    A<char> level;
    B<int> score;
};
template <class T, template <class = T> typename Store> struct Entry {
    Store<> value;
};

int main() {
    Team<> team{{'A'}, {7}};
    Entry<int, Slot> item{{3}};
    return item.value.value + team.score.value + team.level.value;
}
