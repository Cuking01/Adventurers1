#include <algorithm>
#include <iterator>
#include <vector>
#include <type_traits>

struct Record { int group, value; };
int main() {
    Record input[] = {{1, 6}, {2, 9}, {1, 7}, {3, 8}};
    Record out[5]{};
    auto r = std::ranges::remove_copy(input, out, 1, &Record::group);
    if (r.in != input + 4 || r.out != out + 2 || out[0].value != 9 || out[1].value != 8) return -1;
    std::vector<Record> odd;
    auto even = [](int n) { return n % 2 == 0; };
    auto s = std::ranges::remove_copy_if(input, input + 4, std::back_inserter(odd), even, &Record::value);
    if (s.in != input + 4 || odd.size() != 2 || odd[0].value != 9 || odd[1].value != 7) return -2;
    int values[] = {1, 2, 3, 4}, kept[4]{};
    auto t = std::ranges::remove_copy(values, values + 4, kept, 2);
    if (t.in != values + 4 || t.out != kept + 3 || kept[1] != 3) return -3;
    auto u = std::ranges::remove_copy_if(std::vector<int>{1, 2, 3, 5}, kept, even);
    static_assert(std::is_same_v<decltype(u.in), std::ranges::dangling>);
    return u.out == kept + 3 ? kept[0] + kept[1] + kept[2] : -4;
}
