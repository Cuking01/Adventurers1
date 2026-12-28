using U = unsigned long long;

// Every round reads the other side's previous score.
U strategy(U left, U right) {
    for (U turn = 10; turn > 0; --turn) {
        U previous = left;
        left = right + 3 * turn;
        right = previous ^ turn;
    }
    return left;
}

int main() {
    U sum = 0;
    for (U i = 0; i < 32; ++i)
        sum += strategy(~i, i * i) * i;
    return int(sum & 65535);
}
