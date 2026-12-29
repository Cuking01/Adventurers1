#include <typeinfo>

int result;
struct Parent {
    Parent() { if (typeid(*this) == typeid(Parent)) result += 1; }
    virtual ~Parent() { if (typeid(*this) == typeid(Parent)) result += 2; }
};
struct Child : Parent {
    Child() { if (typeid(static_cast<Parent&>(*this)) == typeid(Child)) result += 10; }
    ~Child() { if (typeid(static_cast<Parent&>(*this)) == typeid(Child)) result += 20; }
};
int main() {
    { Child child; }
    return result;
}
