template <class T> struct Score {
    int operator[](T n) const { return int(n) + 1; }
};
template <> int Score<int>::operator[](int n) const {
    return n + 5;
}
int main() {
    return Score<int>{}[4];
}
