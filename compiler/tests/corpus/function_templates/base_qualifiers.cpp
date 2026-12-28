template <class T> struct Base {
    T value;
};
struct Prefix {
    int ignored;
};
struct Score : Prefix, Base<int> {};

template <class T> int read(Base<T>& value) {
    return ++value.value;
}
template <class T> int read(const Base<T>& value) {
    return value.value + 10;
}
template <class T> int read(Base<T>&& value) {
    return value.value + 20;
}
template <class T> int read(const Base<T>&& value) {
    return value.value + 30;
}
template <class T> int inspect(Base<T>* value) {
    return ++value->value;
}
template <class T> int inspect(const Base<T>* value) {
    return value->value + 40;
}

int main() {
    Score score{{7}, {1}};
    const Score& fixed = score;
    if (read(score) != 2 || read(fixed) != 12 || score.value != 2) return -1;
    if (inspect(&score) != 3 || inspect(&fixed) != 43 || score.ignored != 7) return -2;
    return read(static_cast<Score&&>(score)) * 100 + read(static_cast<const Score&&>(fixed));
}
