template<class T> struct Box { T value; };
struct Base : Box<int> {};
template<class... A, class T>
int extract(const Box<T>& v, A... xs) { return int(v.value) + (0 + ... + xs); }
template<class... A, template<class> class C, class T>
int read(C<T> v, A... xs) { return int(v.value) + sizeof...(xs); }
template<class... A, class T>
int pick(T, A...) { return 1; }
template<class... A, class T>
int pick(T*, A...) { return 2; }
template<class... A, class T>
int count(T, A...) { static int n; return ++n; }
template<class... A, class U>
int both(U, U, A...) { return 1; }
int main() {
    int n = 2;
    Base x;
    x.value = 7;
    int r = extract(x, 1, 2) + read(Box<int>{4}, 3) + pick(&n, n) + pick(1, n);
    r += count(2, n);
    r += count(0.5, n) * 2;
    r += count(3, n) * 3;
    return r + both(1, 2, 3);
}
