struct Column {
    static constexpr int points[3] = {2, 4, 7};
    static constexpr const int* best = points + 2;
};
constexpr auto ptr = Column::best;
static_assert(*ptr == 7);
int main() {
    return *ptr + int(ptr - Column::points);
}
