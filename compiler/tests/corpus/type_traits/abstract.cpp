#include <type_traits>
struct Base {
    virtual int price() const = 0;
    virtual ~Base() = default;
};
struct Pending : Base {};
struct Active : Pending {
    int price() const override { return 4; }
};
struct Reopen : Active {
    int price() const override = 0;
};
struct Other : Base {};
struct Mixed : Active, Other {};
struct Complete : Mixed {
    int price() const override { return 7; }
};
static_assert(std::is_abstract_v<Base> && std::is_abstract_v<Pending>);
static_assert(!std::is_abstract_v<Active> && std::is_abstract_v<Reopen>);
static_assert(std::is_abstract_v<Mixed> && !std::is_abstract_v<Complete>);
static_assert(std::has_virtual_destructor_v<Complete> && std::has_virtual_destructor_v<Pending>);
static_assert(std::is_polymorphic_v<Pending> && std::is_polymorphic_v<const Complete>);
static_assert(!std::is_aggregate_v<Active> && !std::is_empty_v<Pending>);
int main() {
    Complete c;
    Base& b = static_cast<Other&>(c);
    return b.price();
}
