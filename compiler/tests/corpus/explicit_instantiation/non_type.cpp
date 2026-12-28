template <int Factor> int score(int n) {
    return n * Factor;
}
template int score<7>(int);
int main() {
    return score<7>(3);
}
