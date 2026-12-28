constexpr int U = 11;
template <int I = 2, int J> int score(int x = I + J + U);
template <int U, int V = U + 3> int score(int x) {
    return U + x + V;
}

int main() {
    return score();
}
