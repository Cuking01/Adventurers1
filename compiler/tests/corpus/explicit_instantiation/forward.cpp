template <class T> int score(T n);
template int score<int>(int);
template <class U> int score(U n) {
    return int(n) + 1;
}
int main() {
    return score(5);
}
