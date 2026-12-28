constexpr const int& offset = 4;
constexpr const int& alias = offset;
constexpr const int* address = &offset;
constexpr int&& stock = 8;
static_assert(offset == 4 && address == &alias && *address == 4);

struct Log {
    int stamp;
    int values[3];
};
constexpr const int& count = Log{7, {1, 9, 4}}.values[1];

int main() {
    int before = stock;
    stock += *address;
    return before + stock + count + (&alias == &offset);
}
