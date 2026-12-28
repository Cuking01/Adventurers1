template <class T> struct Score {
    int read(T n) const { return int(n) + 1; }
};
using Local = Score<int>;
template <> int Local::read(int n) const {
    return n + 5;
}
int main() {
    int (Local::*callback)(int) const = &Local::read;
    return (Local{}.*callback)(4);
}
