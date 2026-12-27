template <class T> struct MustHaveScore {
    static_assert(T::score > 0);
    T value;
};
template <class T> struct Holder {
    T* reference;
};

template <class T> struct Link {
    Link<T*>* next;
    int payload;
};

int main() {
    Holder<MustHaveScore<int>> slot{};
    Link<int> first{nullptr, 4};
    return (slot.reference == nullptr ? 5 : 0) + first.payload;
}
