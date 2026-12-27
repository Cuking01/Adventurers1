template <class T>
T rank(T value) {
    return value + 1;
}

template <class T>
T rank(T left, T right) {
    return left > right ? left : right;
}

int main() {
    return rank(4) * 100 + rank(3, 8) * 10 + rank<int>(7, 2);
}
