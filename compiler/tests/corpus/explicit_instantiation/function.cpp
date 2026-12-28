template <class T> int score(T n) {
    return int(n) + 1;
}
template int score<int>(int);
template int score(double);
int main() {
    return score(7) + score(2.5);
}
