#include <new>

using Row = int[2];
int score(int n) {
    auto first = new Row[1]{1, 2};
    auto second = new Row[]{1, 2, 3};
    int serial = 0;
    auto table = new int[n][2]{++serial, ++serial, {++serial}, ++serial};
    int sum = first[0][1] + second[1][0] + second[1][1] + table[n - 1][1];
    if (serial != 4 || table[0][1] != 2 || table[1][0] != 3 || table[1][1] || table[2][0] != 4) sum = -1;
    delete[] table;
    delete[] second;
    delete[] first;
    return sum;
}
int main() {
    auto name = new char[]{"red"};
    auto team = new char[2][4]{{'a'}, 'i', 'c', 'e'};
    int total = score(4) * 10 + name[2] - 'a' + name[3] + team[1][1] - 'b';
    delete[] team;
    delete[] name;
    return total;
}
