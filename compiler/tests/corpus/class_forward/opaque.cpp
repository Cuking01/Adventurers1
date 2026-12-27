template <class> struct Handle;
template <class T> using Pointer = Handle<T>*;
struct Slot {
    Pointer<int> target;
    Handle<char>* other;
};
template <class T> int token(Handle<T>*) {
    return 3;
}

int main() {
    Slot slot{};
    return token(slot.target) + (slot.other == nullptr ? 9 : 0);
}
