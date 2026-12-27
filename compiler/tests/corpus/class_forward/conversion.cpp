template <class T> struct Reading {
    T value;
    operator int() const { return int(value); }
};

// The signature only names a reference. The compiler must discover the
// conversion during lowering even when no Reading<char> is created here.
int sample(const Reading<char>& value) {
    return value;
}
int sample(const Reading<int>& value) {
    return value;
}

int main() {
    Reading<int> input{6};
    return sample(input);
}
