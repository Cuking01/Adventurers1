#include <typeinfo>

struct Root { virtual int score() const { return 1; } };
struct A : Root {};
struct B : Root { int score() const override { return 3; } };
struct Derived : A, B { int score() const override { return 7; } };
struct Inherited : A {};
struct Plain { int unused; };

int calls;
Root& observe(Root& item) { ++calls; return item; }
bool asDerived(const Root& obj) { return typeid(obj) == typeid(Derived); }
Plain* missing() { ++calls; return nullptr; }
Derived construct() { ++calls; return {}; }

int main() {
    Derived item;
    A* left = &item;
    B* right = &item;
    if (!asDerived(*left) || !asDerived(*right) || typeid(*right) != typeid(*left)) return 1;
    if (typeid(observe(*right)) != typeid(Derived) || calls != 1) return 2;
    if (typeid(static_cast<Root&&>(*left)) == typeid(Root)) return 3;
    if (typeid(*missing()) != typeid(Plain) || typeid(construct()) != typeid(Derived)) return 4;
    if (calls != 1 || right->score() != 7) return 5;
    Inherited child;
    A& ref = child;
    if (typeid(ref) != typeid(Inherited)) return 6;
    Root copy = *left;
    if (typeid(copy) != typeid(Root)) return 7;
    return 42;
}
