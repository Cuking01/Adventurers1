template <class> struct Policy {};
template <class T> struct Policy<T*> {
    template <class U> int score(U n) const { return int(n) + 1; }
};
template int Policy<int*>::score<double>(double) const;
int main() {
    return Policy<int*>{}.score(4.0);
}
