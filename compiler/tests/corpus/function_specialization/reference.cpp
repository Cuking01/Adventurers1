template <class T> T& next(T& value) {
    ++value;
    return value;
}
template <> int& next<int>(int& value) {
    value += 3;
    return value;
}
int main() {
    int x = 5;
    next(x)++;
    return x;
}
