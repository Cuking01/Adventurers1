template <class Value> struct Team {
    template <class Role> struct Member;
};
using First = Team<int>::Member<double>;
First* active;

template <class V> template <class R> struct Team<V>::Member {
    V hp;
    R power;
    Member* next;
    Team* owner;
};
int main() {
    Team<int> group;
    First member{7, 5.5, nullptr, &group};
    active = &member;
    Team<int>::Member<double> leader{4, 2.5, active, &group};
    return leader.next->hp + int(active->power) + (active->owner == &group);
}
