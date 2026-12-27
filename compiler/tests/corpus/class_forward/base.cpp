template <class T> struct Base;
template <class T> struct Derived;
template <class T> struct Base {
    int value;
};
template <class T> struct Derived : Base<T> {
    int extra;
};

// Conversion from a pointer needs the inheritance relationship even
// when no object of the specialization is ever constructed.
int adjust(Derived<int>* derived) {
    Base<int>* base = derived;
    return base == nullptr;
}

int main() {
    Derived<char> actor{{6}, 2};
    return adjust(nullptr) + actor.value + actor.extra;
}
