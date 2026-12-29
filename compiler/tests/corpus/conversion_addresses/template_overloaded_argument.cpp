struct Base {
    template <class T> operator T() const { return T(21); }
};
struct Hero : Base {};
using Read = int (Hero::*)() const;

int score(int) { return 0; }
int score(Read read) { return (Hero{}.*read)(); }

int apply(const Read& read) { return (Hero{}.*read)(); }

int main() {
    return score(&Base::operator int) + apply(&Base::operator int);
}
