template <class T> int choose(T value) {
    int result = 2;
    if constexpr (sizeof(T) == sizeof(int)) {
        result = int(value);
        goto ready;
    } else {
        result = 5;
    }
    ++result;
ready:
    return result;
}
int main() {
    return choose(8);
}
