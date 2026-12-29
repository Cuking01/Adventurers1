constexpr int read(int* const& p) { return p[1]; }
constexpr int read_square(const int* const& p) { return p[0] * p[0]; }
constexpr int read_last(int*&& p) { return p[2]; }
constexpr int read_array(const int (&data)[3]) { return data[0]; }
constexpr int twice(int i) { return 2 * i; }
using Callback = int (*)(int);
constexpr int invoke(Callback const& cb, int n) { return cb(n); }

constexpr int total() {
    int data[] = {3, 4, 5};
    const int immutable[] = {6};
    return read(data) + read_last(data) + read_square(data) + read_square(immutable)
           + read_array(data) - invoke(twice, 3);
}
static_assert(total() == 51);
int main() { return total() - 9; }
