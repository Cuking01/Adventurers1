struct Entry {
    int values[2];
    bool operator==(const Entry&) const = default;
};
struct Team {
    Entry a;
    int extra;
    bool operator==(const Team&) const = default;
};
int main() {
    Team a{{{1, 3}}, 8};
    Team b = a;
    int same = a == b;
    b.a.values[1]++;
    return 10 * same + (a != b);
}
