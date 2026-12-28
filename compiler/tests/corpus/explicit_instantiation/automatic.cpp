template <class T> auto score(T n) {
    return n + 1;
}
template auto score<int>(int);
int main() {
    return score(4);
}
