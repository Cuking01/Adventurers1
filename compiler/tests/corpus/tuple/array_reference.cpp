#include <tuple>
#include <type_traits>
#include <utility>
using Row = int[3];
using Read = std::tuple<const Row&, double>;
using Write = std::tuple<Row&, int>;
using Pair = std::pair<Row&, int>;
static_assert(std::is_constructible_v<Read, const Pair&>);
static_assert(std::is_constructible_v<Write, const Pair&>);
static_assert(!std::is_assignable_v<Read&, Pair>);
static_assert(!std::is_assignable_v<Write&, Pair>);
int main() {
    Row row{1, 2, 3};
    const Pair source{row, 7};
    Read snapshot(source);
    Write live(source);
    std::get<0>(live)[1] = 9;
    std::tuple copy(snapshot);
    static_assert(std::is_same_v<decltype(copy), Read>);
    return std::get<0>(copy)[1] + std::get<1>(live);
}
