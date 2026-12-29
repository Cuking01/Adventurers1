#include <algorithm>
int main() {
    int a[] = {1, 4, 6, 4, 9}, prefix[] = {1, 4}, suffix[] = {4, 9}, mid[] = {4, 6};
#if defined(__ADV_RANGE_SEARCH_23)
    bool member = std::ranges::contains(a, 4) && !std::ranges::contains(a, 7);
    bool head = std::ranges::starts_with(a, prefix) && !std::ranges::starts_with(prefix, a);
    bool tail = std::ranges::ends_with(a, suffix) && !std::ranges::ends_with(suffix, a);
    bool contains = std::ranges::contains_subrange(a, mid) &&
                    std::ranges::contains_subrange(a, a + 5, prefix, prefix);
#else
    bool member = std::ranges::find(a, 4) != a + 5 && std::ranges::find(a, 7) == a + 5;
    bool head = std::ranges::equal(a, a + 2, prefix, prefix + 2);
    bool tail = std::ranges::equal(a + 3, a + 5, suffix, suffix + 2);
    bool contains = !std::ranges::search(a, mid).empty();
#endif
    return member + head * 2 + tail * 4 + contains * 8;
}
