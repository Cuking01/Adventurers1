struct First {
    template <class T> using Value = T*;
};
struct Second {
    template <class T> using Value = T;
};
template <class T> struct Store {
    template <class U> static inline int calls = 1;
    template <class U> static int increment() { return ++calls<U>; }
};
int main() {
    Second::Value<int> hp = 5;
    First::Value<int> ptr = &hp;
    Store<int>::calls<double> = 8;
    int a = Store<int>::increment<double>();
    int b = Store<double>::increment<int>();
    return *ptr * 100 + a * 10 + b;
}
