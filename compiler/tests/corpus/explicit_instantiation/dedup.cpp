template <class T> int next(T points) {
    static int count = 0;
    return int(points) + ++count;
}
int (*callback)(int) = &next<int>;
template int next<int>(int);
int main() {
    int a = next(4);
    int b = callback(5);
    return a * 10 + b;
}
