template <int N> struct Score {};
template <> struct Score<3> {
    operator int() const;
};
Score<(1 + 2)>::operator int() const {
    return 3;
}
int main() {
    return Score<3>{};
}
