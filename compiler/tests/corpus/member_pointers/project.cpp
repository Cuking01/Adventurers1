struct Stat {
    int hp, mp;
};
template <class C, class T> T& project(C& object, T C::*field) {
    return object.*field;
}
int score(const Stat* p, int Stat::*member) {
    return member ? p->*member : 7;
}
int main() {
    Stat s{7, 8};
    int Stat::*fields[] = {&Stat::hp, &Stat::mp, nullptr};
    project(s, fields[1]) += s.*fields[0];
    int n = 0;
    for (auto field : fields)
        n = n * 10 + score(&s, field);
    return n;
}
