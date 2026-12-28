template <class T> struct Score {
    static int read(T n) { return int(n) + 1; }
};
template <> int Score<int>::read(int n) {
    return n + 5;
}
template int Score<int>::read(int);
int main() {
    return Score<int>::read(4);
}
