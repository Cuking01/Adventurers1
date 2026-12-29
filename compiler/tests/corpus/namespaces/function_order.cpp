int weight(double);

auto callback() {
    return &weight;
}
int first() {
    return weight(1);
}

template <class T> int generic(T n) {
    return weight(n);
}

int weight(int) {
    return 2;
}
int weight(double) {
    return 10;
}

// A delayed body and a template both see the original declaration.
// A use after the overload sees both functions.
int main() {
    return first() + generic(1) + generic(1.0) + callback()(1) + weight(1);
}
