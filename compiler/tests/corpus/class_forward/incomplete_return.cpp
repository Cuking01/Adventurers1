template <class T> struct Point;
Point<int> reflect(Point<int>);
template <class V> struct Point {
    V x;
    V y;
};
Point<int> reflect(Point<int> p) {
    return Point<int>{p.y, p.x};
}
int main() {
    Point<int> point{7, 9};
    auto other = reflect(point);
    return other.x * 10 + other.y;
}
