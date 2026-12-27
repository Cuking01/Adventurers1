#include <initializer_list>

int take(int& index) {
    ++index;
    return index;
}

int main() {
    int index = 0;
    int order = 0;
    for (int value : {take(index), take(index), take(index), take(index)}) {
        if (value == 2) continue;
        order = order * 10 + value;
        if (value == 3) break;
    }
    return index * 100 + order;
}
