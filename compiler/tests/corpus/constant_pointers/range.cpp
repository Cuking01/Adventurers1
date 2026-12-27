constexpr int trend() {
    int values[] = {2, 4, 7, 9};
    auto p = &values[0];
    int out = 0;
    for (int& x : values) {
        out += &x - p;
        x += out;
    }
    return values[3];
}
static_assert(trend() == 15);
int main() {
    return trend();
}
