#include <new>

template <class Value> struct Points;
using Counter = Points<int>;
using Bonus = Points<double>;
template <class T> struct Points {
    T score;
    explicit Points(T n = 2) : score(n) {}
    int read() const { return int(score); }
};

int main() {
    auto single = new Counter(7);
    auto array = new Bonus[2];
    auto extra = static_cast<Points<char>>('A');
    int value = single->read() + array[1].read() + extra.read();
    delete[] array;
    delete single;
    return value;
}
