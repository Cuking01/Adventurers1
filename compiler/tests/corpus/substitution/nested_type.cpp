struct Unit {
    using score_type = int;
    int n;
};
template <class T> typename T::score_type weight(const T& x) {
    return x.n;
}
int weight(int value) {
    return value + 1;
}
int main() {
    return weight(Unit{3}) + weight(2);
}
