template <class T> int score(T n) {
    return n.value;
}
template <class T> int score(T* n) {
    return *n + 2;
}
template int score(int*);
int main() {
    int n = 4;
    return score(&n);
}
