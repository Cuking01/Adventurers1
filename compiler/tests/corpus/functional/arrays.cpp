#include <functional>

int main() {
    int amounts[] = {1, 2, 3};
    auto whole = std::ref(amounts);
    auto view = std::cref(amounts);
    whole.get()[1] += 5;
    return int(sizeof(whole.get()) / sizeof(int)) * 100 + view.get()[1];
}
