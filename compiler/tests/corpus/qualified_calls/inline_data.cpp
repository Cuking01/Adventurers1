struct Policy {
    template <class T> static int score(T v) { return v + 2; }
    static inline int cap = Policy::score(4);
};
int main() {
    return Policy::cap;
}
