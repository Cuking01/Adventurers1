template <class Team> struct Buff {
    template <class Value> struct Counter;
};
using Chosen = Buff<int>::Counter<double>;
Chosen* active;
template <> template <> struct Buff<int>::Counter<double> {
    int n;
};
int main() {
    Chosen counter{5};
    active = &counter;
    return active->n;
}
