template <class T>
struct Box {
    T value;
};

int main() {
    Box<Box<int>> outer{{7}};
    Box<int> copy = outer.value;
    outer.value.value += 2;
    copy.value -= 3;
    return outer.value.value * 10 + copy.value;
}
