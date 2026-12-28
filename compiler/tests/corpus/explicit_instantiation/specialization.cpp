template <class T> int score(T n) {
    return n.hp;
}
template <> int score<int>(int n) {
    return n + 4;
}
template int score<int>(int);
int main() {
    return score(1);
}
