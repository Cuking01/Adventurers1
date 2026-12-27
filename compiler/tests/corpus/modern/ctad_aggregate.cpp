template <class T> struct Range {
    T low, high;
};
template <class A, class B> struct Split {
    A first;
    B second;
};
int main() {
    int n = 3;
    Range r{n, n + 7};
    Split pair{r, 5.5};
    return int(pair.second * (pair.first.high - pair.first.low));
}
