template <class T> struct Key {
    T value;
};
template <class T> struct Score {};
template <> struct Score<Key<int>> {
    operator int() const;
};
Score<Key<int>>::operator int() const {
    return 7;
}
int main() {
    return Score<Key<int>>{};
}
