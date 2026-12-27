struct Left {
    int x;
};
struct Right {
    int y;
};
struct Both : Left, Right {
    int z;
};
constexpr Both data[] = {{{1}, {2}, 3}, {{4}, {5}, 6}};
constexpr const Right* y = data + 1;
constexpr const Both* b = static_cast<const Both*>(y);
static_assert(y->y == 5 && b->z == 6 && b == &data[1]);
int main() {
    return y->y + b->z + int(b - data);
}
