# advcc 惰性视图

`<ranges>` 提供 std::views，也可写 std::ranges::views。筛选和变换只在遍历时求值。视图可以直接交给支持区间的算法。

```cpp
#include <algorithm>
#include <ranges>

struct Actor { int id; int hp; };

int main() {
    Actor team[] = {{1, 0}, {2, 41}, {3, 18}, {4, 30}};
    auto alive = std::views::filter([](const Actor& x) { return x.hp > 0; });
    auto ids = alive | std::views::transform(&Actor::id) | std::views::take(2);
    int result[2]{};
    auto r = std::ranges::copy(team | ids, result);
    return r.out == result + 2 ? 10 * result[0] + result[1] : -1;
}
```

## 可用操作

- all 借用左值容器，接收右值容器的所有权。已有视图按值复制或移动。single 和 empty 生成单元素与空视图。
- iota 支持同类型的起点和终点。只给起点时生成无界序列。要求区间递增且运算可表示。对无界序列做全量遍历、排序或翻转前要先限制长度。
- filter 在 begin 和递增迭代器时查找匹配项。修改筛选结果时要让修改后的元素仍符合谓词。
- transform 支持函数对象和成员指针，按返回类型保留引用。keys、values 和 elements 按元组位置进行变换。对 map 使用 values 可以直接修改映射值。
- take 与 drop 要求非负数量，超过长度时按实际区间处理。对可直接偏移的序列使用游标算术，对筛选结果使用计数和终点判断。reverse 要求能反向移动，遇到单独的哨兵时可能先遍历一次以确定终点。
- take_while 保留从开头起连续满足条件的前缀，到首个不满足条件的位置停止。drop_while 丢弃这个前缀，保留其余所有元素。二者也能用于无界 iota，调用方要确保遍历可以结束。
- filter 和 drop_while 对前向及更强的底层迭代器缓存首次匹配的位置，适用于数组和树节点等。缓存要求迭代器能默认构造并能复制赋值。单遍输入不缓存。复制或移动视图时，新视图会在第一次 begin 时重新定位，避免保留旧视图中的引用。底层数据变化导致匹配位置变化时，重新构造视图。费用见 docs/advcc-stdlib-costs.md。
- as_rvalue 只改变解引用结果。对元素引用使用移动迭代器，已有右值或按值生成的范围保持原样。实际移动发生在消费元素时。可衔接 append_range、insert_range 和 ranges::to，见 compiler/tests/corpus/range_containers/move_view.cpp。
- 可以预先组合多个适配器，再将组合应用于不同输入。保留函数对象也会保留它捕获的引用。使用前要保证被引用对象仍然存活。

## 生命周期

ref_view 不拥有数据。owning_view 持有传入的临时容器，只能移动。临时 initializer_list 的元素寿命无法通过复制列表描述符延长，因此不能直接交给 all。

filter 和 transform 的迭代器还引用视图中的函数对象。对这种临时视图调用查找算法，返回的位置是 std::ranges::dangling。take_while 的哨兵引用谓词，临时视图同样不能借出结果。take、drop、reverse、drop_while 和 as_rvalue 可以保留底层视图的借用属性。需要迭代器时，先保存视图对象再查找。跨越视图的移动或销毁、底层容器重新分配后，都应重新获取迭代器。

首版没有通用 view_interface 基类或任意第三方视图的定制协议。例子位于 compiler/tests/corpus/range_algorithms/v_*.cpp。

## 区间约束

可在模板上使用 range、borrowed_range、common_range、sized_range、view 和 viewable_range，或按遍历能力选择 input_range、output_range、forward_range、bidirectional_range、random_access_range 及 contiguous_range。脚本库根据现有端点、解引用、迭代器分类和偏移能力做筛选，连续区间只识别指针迭代器。自定义迭代器应显式提供分类。当前未覆盖标准中所有第三方定制点及语义要求。

对自定义单遍输入，迭代器应声明 iterator_concept 或 iterator_category 为 input_iterator_tag。filter、transform 和 take 会保留这种限制。向 sample 传递经过筛选的单遍输入时，输出需要随机访问，算法只遍历源一次。回归见 compiler/tests/corpus/range_algorithms/v_input.cpp。
