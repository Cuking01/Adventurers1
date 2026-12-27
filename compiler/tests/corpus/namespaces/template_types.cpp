namespace board {
inline namespace v1 {
template <class T> struct Tile {
    T value;
};
} // namespace v1
template <class T> constexpr int read(Tile<T> tile) {
    return tile.value;
}
} // namespace board
namespace sample {
using board::Tile;
namespace storage = board;
template <class T> constexpr int sum(Tile<T> a, storage::Tile<T> b) {
    return a.value + b.value;
}
} // namespace sample
namespace test {
using namespace board;
template <class T> constexpr int run(Tile<T> item) {
    return read(item);
}
} // namespace test
static_assert(test::run(board::v1::Tile<int>{4}) == 4);
int main() {
    board::Tile<int> one{5};
    sample::Tile<int> two{7};
    return read(one) + sample::sum(one, two) + test::run(two);
}
