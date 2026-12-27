#include <algorithm>

int main() {
    int source[] = {2, 6, 3, 7, 9};
    int output[7];
    std::fill(output, output + 7, -1);
    if (std::copy(source, source, output) != output) return -1;
    if (std::copy(source, source + 2, output) != output + 2) return -2;
    int limit = 5;
    auto tail = std::copy_if(source, source + 5, output + 2, [limit](int x) { return x > limit; });
    if (tail != output + 5 || *tail != -1 || output[0] != 2 || output[1] != 6) return -3;
    if (std::fill_n(tail, -2, 4) != tail || *tail != -1) return -4;
    if (std::fill_n(tail, 2, 3) != output + 7) return -5;
    std::reverse(output + 2, output + 6);
    return output[2] * 1000 + output[3] * 100 + output[4] * 10 + output[5] + output[6];
}
