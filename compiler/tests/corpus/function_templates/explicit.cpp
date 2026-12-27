template <class T>
T quotient(T x, T y) {
    return x / y;
}

int main() {
    int whole = quotient(7, 2);
    double exact = quotient<double>(7, 2);
    int truncated = quotient<int>(8.0, 3.0);
    return whole * 100 + int(exact * 10) + truncated;
}
