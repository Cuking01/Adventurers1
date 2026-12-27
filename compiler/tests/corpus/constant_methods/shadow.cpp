struct Data {
    int n;
};
constexpr Data value{7};
constexpr int local() {
    Data value{11};
    value.n += 2;
    return value.n;
}
static_assert(local() == 13);
int main() {
    return value.n * 10 + local();
}
