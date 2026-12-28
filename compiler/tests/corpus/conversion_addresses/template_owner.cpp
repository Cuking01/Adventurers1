template <class N> struct Score {
    N points;
    template <class T> operator T() const { return T(points + 3); }
};

int main() {
    int (Score<int>::*read)() const = &Score<int>::operator int;
    return (Score<int>{4}.*read)();
}
