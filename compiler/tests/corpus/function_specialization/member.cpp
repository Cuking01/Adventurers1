struct Policy {
    int bonus;
    template <class T> int select(T value) const { return bonus + int(value); }
};
template <> int Policy::select<int>(int value) const {
    return value * bonus;
}
int main() {
    Policy p{7};
    return p.select(3) + p.select(5.0);
}
