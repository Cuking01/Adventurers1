template <class T> bool odd(T);
template <class T> bool even(T);

template <typename A> bool odd(A n) {
    return n > 0 && even(n - 1);
}
template <typename B> bool even(B n) {
    return n == 0 || odd(n - 1);
}

int main() {
    return odd(13) + odd(4) * 2 + even(6) * 4 + even(7) * 8;
}
