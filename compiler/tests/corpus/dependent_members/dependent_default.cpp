template <class T> struct Policy {
    template <T N = T{3}> T score(T points = T{4});
};
template <class X> template <X M> X Policy<X>::score(X points) {
    return M * points;
}

int main() {
    return Policy<int>{}.score();
}
