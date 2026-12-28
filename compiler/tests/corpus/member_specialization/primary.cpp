template <class T> struct Score {
    int read(T n) const { return n.hp; }
};
template <> int Score<int>::read(int n) const {
    return n + 5;
}
template struct Score<int>;
int main() {
    return Score<int>{}.read(3);
}
