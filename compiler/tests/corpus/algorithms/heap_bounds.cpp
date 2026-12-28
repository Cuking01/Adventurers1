#include <algorithm>
#include <functional>

int main() {
    int numbers[] = {8, 7, 3, 1, 7, 4, 3, 8};
    int* last = numbers + 8;
    std::make_heap(numbers, numbers);
    std::sort_heap(numbers, numbers);
    if (!std::is_heap(numbers, numbers)) return -1;
    if (std::is_heap_until(numbers, numbers + 1) != numbers + 1) return -2;
    if (std::is_heap_until(numbers, last) != numbers + 5) return -3;
    if (std::is_heap(numbers, last)) return -4;
    std::push_heap(numbers, numbers + 1);
    std::pop_heap(numbers, numbers + 1);
    if (numbers[0] != 8) return -5;
    std::make_heap(numbers, last);
    if (std::is_heap_until(numbers, last) != last) return -6;
    std::pop_heap(numbers, last);
    if (last[-1] != 8 || numbers[0] != 8 || !std::is_heap(numbers, last - 1)) return -7;
    std::sort_heap(numbers, last - 1);
    if (!std::is_sorted(numbers, last)) return -8;
    std::greater<> reverse;
    if (std::is_heap_until(numbers, last, reverse) != last) return -9;
    std::sort_heap(numbers, last, reverse);
    if (!std::is_sorted(numbers, last, reverse)) return -10;
    return numbers[0] * 10 + numbers[7];
}
