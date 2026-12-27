#include <array>
#include <span>
#include <type_traits>

int main() {
    std::array<int, 4> costs{2, 4, 8, 16};
    using Row = std::span<const int, 4>;
    static_assert(std::is_same_v<Row::element_type, const int>);
    static_assert(std::is_same_v<Row::value_type, int>);
    static_assert(std::is_same_v<Row::reference, const int&>);
    static_assert(Row::extent == 4);
    static_assert(std::span<int>::extent == std::dynamic_extent);
    Row row(costs.data(), costs.size());
    Row::size_type count = row.size();
    Row::element_type first = row.front();
    Row::value_type copy = first;
    ++copy;
    if (row.size_bytes() != count * sizeof(int)) return -1;
    auto middle = row.subspan(1, 2);
    if (middle.extent != std::dynamic_extent || middle.data() != &costs[1]) return -2;
    return copy * 10 + middle.back() + count;
}
