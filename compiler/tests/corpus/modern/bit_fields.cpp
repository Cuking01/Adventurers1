// Keep the results independent of the host's physical packing and int width.
struct Header {
    unsigned long long left : 21, right : 21, parent : 21;
    bool red : 1;
};

struct Version {
    unsigned major : 8;
    unsigned minor : 8;
    unsigned patch : 16;
};

constexpr int pack(unsigned x) {
    Header h{x, x + 1, x + 2, true};
    auto old = h.right++;
    h.parent += old;
    h.left = h.right = x + 3;
    if (!h.red || h.parent != 2 * x + 3) return -1;
    h.red = false;
    Header copy = h;
    copy.right ^= 1;
    if (copy.red || copy.left != h.left || copy.right == h.right) return -2;
    h = copy;
    return (h.left + h.right + h.parent) & 255;
}
static_assert(pack(2) == 16);
constexpr Version v{.major = 1, .minor = 2, .patch = 300};
static_assert(v.major == 1 && v.minor == 2 && v.patch == 300);
int main() {
    Header h{};
    h.left = h.right = h.parent = 2097151;
    h.red = true;
    ++h.parent;
    if (h.left != 2097151 || h.right != 2097151 || h.parent != 0 || !h.red) return -3;
    return pack(7) + v.minor;
}
