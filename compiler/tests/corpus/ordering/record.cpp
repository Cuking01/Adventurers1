template <class T> struct Box {
    T n;
};
template <class T> constexpr int score(T) {
    return 1;
}
template <class T> constexpr int score(Box<T>) {
    return 2;
}
template <class T> constexpr int score(Box<T*>) {
    return 3;
}
template <class T> constexpr int score(Box<Box<T>>) {
    return 4;
}
int main() {
    int x = 3;
    return score(x) * 1000 + score(Box<int>{x}) * 100 + score(Box<int*>{&x}) * 10 + score(Box<Box<int>>{{x}});
}
