template <class T> struct Score {};
template <class T> struct Score<T*> {
    int read(T n) const { return int(n) + 2; }
};
template <> int Score<int*>::read(int n) const {
    return n + 5;
}
int main() {
    return Score<int*>{}.read(3);
}
