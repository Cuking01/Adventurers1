#if __cpp_fold_expressions != 201603L
#error Expected C++17 fold expressions
#endif

struct Score {
    int value;
};
struct Hero {
    Score own;
    Score* shared;
};

template <class T, class... Members> constexpr decltype(auto) follow(T& root, Members... path) {
    return (root .* ... .* path);
}
template <class T, class... Members> constexpr decltype(auto) indirect(T* root, Members... path) {
    return (root ->* ... ->* path);
}
template <class... T> constexpr int read(T... path) {
    return (... .* path);
}
template <class... T> constexpr int readIndirect(T... path) {
    return (path ->* ...);
}
constexpr int example(int x) {
    Score shared{x};
    Hero hero{{7}, &shared};
    follow(hero, &Hero::own, &Score::value) += x;
    indirect(&hero, &Hero::shared, &Score::value) *= 2;
    return read(hero, &Hero::own, &Score::value) + readIndirect(&shared, &Score::value);
}
static_assert(example(4) == 19);
int main() {
    return example(9);
}
