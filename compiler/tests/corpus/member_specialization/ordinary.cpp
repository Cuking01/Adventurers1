template <class T> struct Score {
    int read(T n = T{4}) const { return int(n) + 1; }
};
template <> int Score<int>::read(int points) const {
    return points + 5;
}
int main() {
    return Score<int>{}.read() + Score<double>{}.read(2.5);
}
