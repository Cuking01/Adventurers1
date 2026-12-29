#include <algorithm>
struct Test {
    int* count;
    bool operator()(int n) const {
        ++*count;
        return n == 5 || n == 3;
    }
};
int main() {
    int values[] = {4, 5, 9};
    int count = 0;
    Test pred{&count};
    auto end = std::ranges::replace_if(values, pred, 3);
    if (end != values + 3 || values[1] != 3 || count != 3) return -1;
    auto tail = std::ranges::remove_if(values, pred);
    if (tail.begin() != values + 2 || values[1] != 9 || count != 6) return -2;
    return values[0] + values[1];
}
