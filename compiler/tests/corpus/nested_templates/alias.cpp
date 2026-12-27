struct Score {
    template <class T> using Pointer = T*;
    template <class T> using Cref = const T&;
    template <class T> static T load(Cref<T> value) { return value; }
};
int main() {
    int health = 9;
    Score::Pointer<int> ptr = &health;
    return Score::load<int>(*ptr);
}
