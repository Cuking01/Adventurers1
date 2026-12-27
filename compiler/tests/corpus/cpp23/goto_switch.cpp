constexpr int action(int x) {
    switch (x) {
    nonzero:
    case 1:
        return x + 3;
    case 2:
        goto nonzero;
    default:
        return 0;
    }
}
static_assert(action(1) == 4);
int main() {
    return action(2);
}
