struct Policy {
    template <class T> int operator()(T x) const;
};
template <class U> int Policy::operator()(U n) const {
    return int(n) + 2;
}
int main() {
    return Policy{}(4);
}
