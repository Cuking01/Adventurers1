constexpr int run(int n) {
    int sum = 0;
    switch (n) {
    case 0:
    case 1:
        sum = 7;
        [[fallthrough]];
    case 2:
        switch (n) {
        case 0:
            sum += 4;
            [[fallthrough]];
        default:
            sum += 2;
        }
        break;
    case 3:
        if (n)
            return -1;
        else
            return 1;
    default:
        sum = 100;
    }
    return sum;
}
static_assert(run(0) == 13);
int main() { return run(0) + run(1) + run(2) + run(3) + run(4); }
