template <class T> struct Score {
    int read(T n) const = delete;
};
template <> int Score<int>::read(int n) const {
    return n + 5;
}
int main() {
    return Score<int>{}.read(3);
}
