template <class T> T probe();
template <class T> T* address(T&);
template <class U> U* address(U& v) {
    return &v;
}

struct Counter {
    int current;
};
using Count = decltype(probe<Counter>().current);
using Ptr = decltype(address(probe<Count&>()));

int main() {
    Count n = 42;
    Ptr p = address(n);
    return *p;
}
