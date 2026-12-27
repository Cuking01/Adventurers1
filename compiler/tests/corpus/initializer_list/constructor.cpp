#include <initializer_list>

struct Score {
    int value;
    Score(int a, int b) : value(a - b) {}
    Score(std::initializer_list<int> items) : value(0) {
        for (int item : items) value += item;
    }
};

int main() {
    Score direct(8, 2);
    Score braces{8, 2};
    Score copy = {1, 2, 3};
    return direct.value * 1000 + braces.value * 10 + copy.value;
}
