#include <type_traits>
struct Tag;
static_assert(std::is_class_v<Tag> && std::is_base_of_v<Tag, const Tag>);
static_assert(!std::is_union_v<Tag> && !std::is_class_v<Tag&>);
struct Tag {};
struct Empty : Tag {
    static int rate;
};
struct Item final : Empty {
    int n;
};
static_assert(std::is_empty_v<Empty> && !std::is_empty_v<const Item>);
static_assert(std::is_final_v<Item> && !std::is_final_v<Empty>);
static_assert(std::is_class<const Item>::value && !std::is_class_v<int>);
static_assert(std::is_base_of_v<const Tag, Item> && !std::is_base_of_v<Item, Empty>);
int main() {
    return std::is_aggregate_v<Item> + 2 * std::is_aggregate_v<int[3]>;
}
