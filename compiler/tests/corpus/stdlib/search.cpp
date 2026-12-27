#include <algorithm>

bool wounded(int hp) { return hp < 30; }

int main() {
    int hp[] = {71, 19, 14, 65, 14, 71};
    int* last = hp + 6;
    if (std::find(hp, last, 72) != last) return -1;
    if (std::min_element(last, last) != last) return -2;
    if (std::find_if(hp, hp, wounded) != hp) return -3;
    int x = std::find(hp, last, 14) - hp;
    int y = std::find_if(hp, last, wounded) - hp;
    int low = std::min_element(hp, last) - hp;
    int high = std::max_element(hp, last) - hp;
    int count = std::count(hp, last, 71);
    int injuries = std::count_if(hp, last, wounded);
    return 100000*x + 10000*y + 1000*low + 100*high + 10*count + injuries;
}
