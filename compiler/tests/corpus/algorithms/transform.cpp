#include <algorithm>

int main() {
    int scores[] = {2, 3, 4};
    int bonus[] = {3, 2, 1};
    int out[3];
    int factor = 2;
    auto scale = [factor](int x) { return x * factor; };
    if (std::transform(scores, scores + 3, scores, scale) != scores + 3) return -1;
    if (std::transform(scores, scores, out, scale) != out) return -2;
    auto add = [](int a, int b) { return a + b; };
    if (std::transform(scores, scores + 3, bonus, out, add) != out + 3) return -3;
    return out[0] * 100 + out[1] * 10 + out[2];
}
