struct Cache {
    template <class T> static inline int count = 0;
    template <class T> static int countOne(T x) { return count<T> += int(x); }
};
int main() {
    Cache::count<int> = 7;
    int a = Cache::countOne(2);
    int b = Cache::countOne(3.0);
    return 100 * a + 10 * b + Cache::count<int>;
}
