namespace demo {
template<class T> concept range = true;
template<class range> int same(range x) { return x; }
template<class T> int eval(T&& range) { return range; }
template<class T> int inspect(const T& range) { return range + 2; }
int read(const range auto& range) { return range + 4; }
}
int main() {
    int n = 12;
    return demo::eval(demo::same(n)) + demo::inspect(n) + demo::read(n);
}
