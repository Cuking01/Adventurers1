template <class T> struct Rule {
    T original;
};
using Selected = Rule<int*>;
Selected* saved;

template <class T> struct Rule<T*> {
    T amount;
    int total() const { return amount * 2; }
};

int main() {
    Selected rule{15};
    saved = &rule;
    return saved->total();
}
