struct Policy {
    template <class T> int score(T n) const;
};
using Callback = decltype(&Policy::score<int>);
template <class U> int Policy::score(U x) const {
    return int(x) + 2;
}
int main() {
    Callback p = &Policy::score<int>;
    return (Policy{}.*p)(4);
}
