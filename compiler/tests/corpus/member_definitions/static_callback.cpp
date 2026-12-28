struct Policy {
    template <class T> static int score(T n);
};
auto callback = &Policy::score<int>;
template <class U> int Policy::score(U x) {
    return int(x) + 2;
}
int main() {
    return callback(5);
}
