template <class T> struct Stat {
    T value;
};
template <> struct Stat<int>;
int Stat<int>::*address;
template <> struct Stat<int> {
    int base, bonus;
};

int main() {
    Stat<int> slot{3, 4};
    address = &Stat<int>::bonus;
    slot.*address += 5;
    return slot.bonus;
}
