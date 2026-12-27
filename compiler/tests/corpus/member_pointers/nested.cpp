struct Point {
    int x, y;
};
struct Marker {
    Point position;
    Point* other;
};
Point Marker::*slot = &Marker::position;
int Point::*axis = &Point::y;
int main() {
    Point p{1, 2};
    Marker m{{3, 4}, &p};
    Point* Marker::*remote = &Marker::other;
    m.*slot.*axis += m.*remote->*axis;
    Point& ref = m.*slot;
    return ref.y * 10 + p.y;
}
