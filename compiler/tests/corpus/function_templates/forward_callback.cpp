template <class T> T apply(T (*fn)(T), T);

template <class U> U apply(U (*run)(U), U current) {
    return run(current);
}

int raise(int x) {
    return x + 1;
}

int main() {
    return apply<int>(&raise, 4);
}
