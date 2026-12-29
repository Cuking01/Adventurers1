# advcc 序列写入和区间算法

`<iterator>` 提供插入、移动和反向迭代器。`<algorithm>` 提供迭代器区间算法和 std::ranges 调用对象。普通区间是左闭右开。按投影筛选时会检查指定属性，copy_if 仍输出完整元素。

```cpp
#include <algorithm>
#include <iterator>
#include <vector>

struct Actor { int id; int hp; };

int main() {
    Actor team[] = {{11, 0}, {12, 40}, {13, 75}};
    std::vector<Actor> alive;
    auto positive = [](int hp) { return hp > 0; };
    std::ranges::copy_if(team, std::back_inserter(alive), positive, &Actor::hp);
    int hp[2]{};
    auto result = std::ranges::transform(alive, hp, [](int v) { return v + 10; }, &Actor::hp);
    return result.out == hp + 2 ? hp[0] + hp[1] : -1;
}
```

## 迭代器

- back_inserter 与 front_inserter 分别调用容器的 push_back、push_front。inserter 用 insert 的返回位置更新游标，可以在 vector 扩容后继续插入。
- make_move_iterator 改变解引用结果的值类别，底层游标仍按原来的方向前进。若结束位置与迭代器类型不同，可使用 move_sentinel 表示终点。把它交给 copy 可以转移 unique_ptr 等只可移动的元素。也可直接用 move 或 ranges::move。
- iterator_traits 能识别对象指针及提供 value_type、difference_type、pointer、reference 的迭代器。自定义迭代器可显式提供 iterator_category。iter_move、iter_swap 支持普通解引用和元素级 swap，尚未提供自定义迭代器级 ADL 钩子。

## 输出和原地改写

普通接口增加 for_each、for_each_n、generate、generate_n、move、copy_backward、move_backward、reverse_copy、rotate_copy、replace、remove_copy、unique_copy、shift_left、shift_right 等。rotate 支持前向迭代器，随机访问的脚本迭代器仍走循环搬移路径。

std::ranges 的 copy、move、copy_if 和一元 transform 返回 in 与 out。二元 transform 在较短输入耗尽时停止，返回 in1、in2 与 out。for_each 返回 in 和执行完成后的 fun。传入临时拥有型容器时，指向这个容器的位置替换成 std::ranges::dangling，输出迭代器保持可用。

rotate_copy、remove_copy、remove_copy_if、replace_copy、replace_copy_if 和 unique_copy 保留输入序列，返回 in 和 out。unique_copy 遇到单遍输入时保留上一个选中值，避免回读失效位置。partition_copy 保序写入两个目标，out1 和 out2 分别是符合条件及其余元素的输出终点。

remove、remove_if、unique 返回待移除尾段。它们会搬动元素，但不会缩短容器。可以把尾段的 begin 和 end 传给容器的 erase。rotate 返回从原首元素的新位置到终点的区间。reverse 返回终点。swap_ranges 在较短输入耗尽时停止。

## 比较与搜索

- equal、mismatch、lexicographical_compare、search、find_first_of、find_end 和 is_permutation 支持分别投影两个输入。search 和 find_end 返回完整匹配段，找不到时返回终点处的空区间。
- 空模式在 search 中匹配起点，在 find_end 中匹配终点。contains_subrange 对空模式返回 true。
- min、max、minmax 可传两个值、非空列表或非空区间。双值形式返回引用，区间形式保留元素副本。minmax 平局时取首个最小值和最后一个最大值。clamp 返回原值或边界的引用。
- next_permutation 和 prev_permutation 返回终点和是否存在下一排列。找不到下一排列时仍会恢复到另一端的排列。
- 部分 C++23 接口也可用，包括 starts_with、ends_with、contains 和 find_last 系列。find_last 返回从最后一个匹配元素到区间末尾的子区间。

用例位于 compiler/tests/corpus/range_algorithms。C++20 原生对照使用等价的较早接口复核 C++23 的搜索结果。

## 合并有序区间

merge 保留相同排序键的相对顺序，两端键相同时先输出左侧。inplace_merge 合并同一随机访问序列中相邻的两个有序段，返回合并后的终点。两边排序依据要与比较器和投影一致。

includes、set_union、set_intersection、set_difference 和 set_symmetric_difference 对重复元素按次数配对。例如某个键在两个输入分别出现三次和两次，对应的并集、交集、左差集和对称差集会分别保留三次、两次、一次和一次。投影只影响比较，输出仍是原元素。交集对匹配项取左侧元素。

区间版本可以分别投影两个输入。set_difference 返回左侧终点和输出位置，其余合并输出操作返回两个输入终点和输出位置。普通迭代器与末尾哨兵类型不同时，交集仍会把两个输入推进到各自终点。

## 取排序后的前若干项

std::ranges::partial_sort_copy 在输出区间中维护一个堆。输入和输出可分别指定投影。与候选值比较时，输入投影读取候选，输出投影读取堆顶。建堆、调整和最终排序只使用输出投影，因此源记录和目标记录可以有不同的成员布局。

结果的 in 到达输入末尾，即使输出区间为空也一样。out 指向实际写入位置之后的首个元素。输入或输出是不可借用的临时区间时，相应结果是 dangling。固定容量输出的剩余部分保持原值。验证见 compiler/tests/corpus/range_algorithms/r_partial_copy.cpp 和 compiler/tests/corpus/llvm/partial_sort_copy.cpp。
