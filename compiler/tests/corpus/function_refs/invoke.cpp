template <class F> int invoke(F&& f) {
    return f(3);
}
int inc(int x) {
    return x + 1;
}
int main() {
    return invoke(inc);
}
