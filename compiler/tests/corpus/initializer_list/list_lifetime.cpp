#include <initializer_list>
int live = 0, order = 0, removed = 0;
struct Entry {
    int id;
    Entry(int n) : id(n) {
        ++live;
        order = order * 10 + n;
    }
    Entry(const Entry&) = delete;
    ~Entry() {
        --live;
        removed = removed * 10 + id;
    }
};
template <class T, unsigned N> int observe(T (&&v)[N]) {
    return live * 10 + v[1].id;
}
template <class T> int observeList(std::initializer_list<T> v) {
    auto copy = v;
    if (copy.begin() != v.begin()) return -1;
    return live * 10 + copy.begin()[1].id;
}
int main() {
    int a = 0;
    // Both elements must stay alive through the right operand of comma.
    int during = (a = observe({Entry(1), Entry(3)}), live);
    if (during != 2 || live != 0 || removed != 31 || a != 23) return -1;
    int b = observeList({Entry(4), Entry(2)});
    if (live != 0 || removed != 3124 || b != 22) return -2;
    return order;
}
