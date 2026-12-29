constexpr int access(void*) { return 2; }
constexpr int access(const void*) { return 7; }

struct Header {};
struct Page : Header {};
constexpr int scan(const Header*) { return 4; }
constexpr int scan(void*) { return 9; }

constexpr int score() {
    char buf[3]{};
    const char source[2]{};
    unsigned words[2]{};
    Page page;
    return access(buf) + access(&buf[0]) + access(source) + access(words) + scan(&page);
}
static_assert(score() == 17);

int main() {
    int value = 0;
    const int* view = &value;
    return score() + access(&value) * 9 + access(view);
}
