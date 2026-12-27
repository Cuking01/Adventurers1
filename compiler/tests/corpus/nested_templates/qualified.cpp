namespace policy {
template <int N> struct Config {
    template <class T> struct Buffer {
        T values[N];
        T operator[](int i) const { return values[i]; }
    };
    template <class T> using Weight = Buffer<T>;
};
} // namespace policy
template <class C> int select(const typename C::template Weight<int>& values, int i) {
    return values[i];
}
int main() {
    using Team = policy::Config<3>;
    Team::Weight<int> weights{{8, 7, 9}};
    return select<Team>(weights, 1) + weights[2];
}
