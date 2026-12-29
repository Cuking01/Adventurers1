#include <unordered_map>
#include <unordered_set>
struct Point {
    int x, y;
    bool operator==(const Point& other) const {
        return x == other.x && y == other.y;
    }
};
namespace std {
template<> struct hash<Point> {
    size_t operator()(const Point& p) const { return p.x * 17 + p.y; }
};
}
int main() {
    std::unordered_map<Point, int> scores;
    scores.insert({{3, 1}, 10});
    scores.insert_or_assign(Point{4, 8}, 11);
    auto duplicate = scores.try_emplace(Point{3, 1}, 33);
    if (duplicate.second || duplicate.first->second != 10) return -1;
    std::unordered_set<int*> pointers;
    pointers.insert(&scores.at({4, 8}));
    scores.reserve(20);
    return **pointers.begin() + scores.at({3, 1});
}
