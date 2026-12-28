template <class T> struct Team {
    template <class U> struct Slot {
        T base;
        U bonus;
        int read() const { return base + int(bonus); }
    };
};
template struct Team<int>::Slot<double>;
int main() {
    return Team<int>::Slot<double>{4, 3.5}.read();
}
