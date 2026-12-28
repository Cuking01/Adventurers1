struct Policy {
    int bonus;
    template <class U> int score(U n) const { return int(n) + bonus; }
};
template int Policy::score<double>(double) const;
int main() {
    return Policy{5}.score(4.0);
}
