template <class T> struct Ref {
    T* p;
    Ref(T& v) : p(&v) {}
    Ref(T&&) = delete;
};
int main() {
    int x = 3;
    Ref r(x);
    return *r.p;
}
