#include <ranges>
#include <vector>
#ifdef __ADV_CONTAINER_RANGES
#include <inplace_vector>
#endif

struct NonCommon {
    struct Stop {
        int* end;
        bool operator==(int* other) const { return end == other; }
        bool operator!=(int* other) const { return end != other; }
    };
    int* first;
    int* last;
    int* begin() const { return first; }
    Stop end() const { return {last}; }
};
bool operator==(int* p, NonCommon::Stop stop) { return p == stop.end; }
bool operator!=(int* p, NonCommon::Stop stop) { return p != stop.end; }

int main() {
    int values[] = {1, 2, 3, 4, 5, 6};
    NonCommon r{values, values + 4};
#ifdef __ADV_CONTAINER_RANGES
    auto v = r | std::ranges::to<std::inplace_vector<int, 6>>();
    v.append_range(NonCommon{values + 4, values + 6});
    if (v.capacity() != 6) return -1;
#else
    std::vector<int> v;
    for (int x : r) v.push_back(x);
    v.insert(v.end(), values + 4, values + 6);
#endif
    int result = 0;
    for (int x : v) result += 2 * x;
    return result;
}
