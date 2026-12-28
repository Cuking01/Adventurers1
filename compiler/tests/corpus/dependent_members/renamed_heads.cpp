template <class T> struct Policy {
    T base;
    template <class U> T score(U x, T bonus = T{1}) const;
};
template <class U> template <class T> U Policy<U>::score(T points, U extra) const {
    return base + U(points) + extra;
}

int main() {
    return Policy<int>{4}.score(3.5) + int(Policy<double>{0.75}.score(3) * 4);
}
