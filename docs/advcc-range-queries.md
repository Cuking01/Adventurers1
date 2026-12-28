# 按成员查询队伍

`<algorithm>` 提供 C++20 风格的 `std::ranges` 查询。可以直接传队伍和成员指针，省去手写循环和提取字段的 lambda。下面在相同血量时选站位靠前的目标，返回 2。

```cpp
#include <algorithm>

struct Target {
    int slot;
    int hp;
};

int main() {
    Target team[] = {{1, 42}, {2, 17}, {3, 17}};
    auto weak = std::ranges::min_element(team, {}, &Target::hp);
    return weak->slot;
}
```

`{}` 选用默认的小于比较。需要先查找有效目标时，可以写 `std::ranges::find_if(team, [](int hp) { return hp > 0; }, &Target::hp)`。结果可能指向末尾，解引用前要检查。投影只提取比较或判断用的值，返回的迭代器仍然指向整个目标。

## 查询接口

以下名字省略 `std::ranges::`。每个调用的首个参数 `r` 都可换成 `first, last`，处理左闭右开区间。末端哨兵可以与迭代器不同类型。投影 `proj` 可以省略，默认直接使用元素。

| 调用 | 结果 |
|---|---|
| find(r, value, proj) | 第一个投影值等于 value 的元素位置 |
| find_if(r, pred, proj)、find_if_not(r, pred, proj) | 第一个满足或不满足谓词的位置 |
| count(r, value, proj)、count_if(r, pred, proj) | 匹配个数，脚本返回 ptrdiff_t |
| any_of(r, pred, proj)、all_of(r, pred, proj)、none_of(r, pred, proj) | 任一、全部、全部不满足。空区间依次返回假、真、真 |
| min_element(r, comp, proj)、max_element(r, comp, proj) | 按 comp 选第一个最小或最大元素的位置，comp 默认使用 less |
| minmax_element(r, comp, proj) | 同时找出第一个最小项和最后一个最大项，结果用 min 和 max 两个字段表示 |

找不到匹配项或在空区间选择最值时，返回与末端相等的迭代器。所有查询至多线性扫描，不分配堆内存。选择最值时比较器须满足严格弱序，输入 n 个元素最多比较 n−1 次，每次比较投影两侧。投影可能反复访问同一元素，宜保持无副作用。

`minmax_element` 先在每对元素中区分较小项和较大项，再与当前极值比较。非空区间的比较次数至多为 `3 * (n - 1) / 2` 向下取整。注意它遇到并列最大值时选最后一个，单独调用 `max_element` 会选第一个。见 compiler/tests/corpus/modern/ranges_extrema.cpp。

谓词、比较器和投影遵循 `std::invoke` 的调用方式。普通对象的数据成员直接读取，成员函数、间接对象和 `std::reference_wrapper` 也可用。需要在调用结束后观察谓词自身的状态时，传入 `std::ref(pred)`。成员访问和接收对象的组合见 compiler/tests/corpus/modern/ranges_receivers.cpp。

内建数组作首个实参时，第二个指针既可能是区间末端，也可能是要查找的值。例如 `std::ranges::find(team, &team[0], &Actor::target)` 查找第一个以零号队员为目标的角色。选择重载时会检查投影后的比较能否成立。见 compiler/tests/corpus/modern/ranges_pointers.cpp。

## 查询有序记录

先按同一比较器和投影排好记录，再根据键查找。对于按 `tick` 递增的行动序列，可以用下面两行选出计时值等于 6 的整段行动。

```cpp
auto first = std::ranges::lower_bound(actions, 6, {}, &Fire::tick);
auto last  = std::ranges::upper_bound(actions, 6, {}, &Fire::tick);
```

- `lower_bound` 返回第一条不排在搜索值之前的记录，`upper_bound` 返回第一条排在搜索值之后的记录。仅需判断是否存在等价项时用 `binary_search`。投影只作用于记录，直接传入要比较的键。
- `equal_range(actions, 6, {}, &Fire::tick)` 可一次取得上述区间。没有匹配记录时，首尾都指向可插入的位置。空区间可以直接交给 range-for 或其他查询。见 compiler/tests/corpus/modern/ranges_subrange.cpp。
- `is_sorted` 判断是否有序，`is_sorted_until` 返回第一个打破顺序的位置。相邻项等价时仍视为有序。两者最多线性扫描一次。
- `distance` 接受区间或迭代器和哨兵。指针对及其反向迭代器测距耗时固定，其他情形逐项前进。二分查找用对数次比较和投影。指针对及其反向迭代器也只需对数次位移，普通前向迭代器最多需要线性次递增。相关用例见 compiler/tests/corpus/modern/ranges_ordered.cpp 和 compiler/tests/corpus/modern/ranges_iterators.cpp。

## 反向和只读访问

处理最近的记录时，可以把反向端点组合成 `std::ranges::subrange`。例如以下返回原数组中最后一个值为 4 的下标 2。

```cpp
#include <algorithm>
#include <ranges>

int main() {
    int slots[] = {1, 4, 4, 7};
    std::ranges::subrange recent(std::ranges::rbegin(slots), std::ranges::rend(slots));
    auto match = std::ranges::find(recent, 4);
    return match == recent.end() ? -1 : match.base() - slots - 1;
}
```

`rbegin` 和 `rend` 优先使用成员函数。没有反向成员时，需要相同类型的首尾迭代器，并支持向前一项移动。空区间不用将起点减一。涉及重排时，读写权限由元素引用类型决定。详见 docs/advcc-views.md。

`data` 返回指向连续元素的首指针，取自 data 成员或指针形式的起始迭代器。反向遍历不满足此条件。`cbegin`、`cend`、`crbegin`、`crend`、`cdata` 按 C++20 规则把区间对象作为 const 访问。对 array 得到只读元素，对 `span<T>` 仍能写 T，完全只读时使用 `span<const T>`。所有这些入口都会拒绝临时所有者。

## 有边界的移动

在有限数量的目标中推进迭代器，可以让 `std::ranges::advance` 在到达末尾时停下。三参数形式原地修改位置，返回有符号的剩余步数。例子里最多跳过三个单位。

```cpp
int slots[] = {1, 4};
auto cursor = std::ranges::begin(slots);
auto end = std::ranges::end(slots);
auto left = std::ranges::advance(cursor, 3, end);
// cursor == end, left == 1
```

- `advance(it, n)` 无边界。两参数形式的第二项也可用哨兵，此时一直移动到给定位置。脚本按整数步数和非整数哨兵区分这两种调用。
- `next` 和 `prev` 返回移动后的副本。负向移动要求双向迭代器。调用者须保证边界位于移动方向上，区间内每一步都合法。
- `subrange::advance(n)` 原地调整起点，`next(n)` 和 `prev(n)` 保留原视图。向末尾移动最多到达尾后。反向移动只知道当前起点，调用者须保留底层存储并确保前方有足够元素。

相关测试见 compiler/tests/corpus/views/movement.cpp、compiler/tests/corpus/views/movement_forward.cpp、compiler/tests/corpus/views/movement_backward.cpp 和 compiler/tests/corpus/views/movement_empty.cpp。

## 临时对象和返回值

| 输入 | 返回位置的查询 |
|---|---|
| 命名数组、容器或视图 | 返回对应的迭代器，保留元素的只读属性 |
| 临时 span、string_view 或 subrange | 可以返回迭代器，调用者负责底层存储的寿命 |
| 临时 array、initializer_list 或普通临时容器 | 照常运行查询，返回不可解引用的 `std::ranges::dangling` |

对临时所有者调用 `minmax_element` 时，min 和 max 都是悬垂标记。调用 `equal_range` 时，整个结果是标记。`borrowed_subrange_t` 表达相应的返回类型。

计数和布尔查询直接返回值，可以安全传入临时容器。需要稍后使用元素时，把所有者保存在具名局部变量中。把临时数组包进 span 不会延长数组寿命。迭代器和哨兵参数本身也不保留所有者信息，调用者须确保它们始终有效。

查询不改变候选的排列。需要实际重排名单、选出已排序的前几项或确定分界时，可用 docs/advcc-algorithms.md 中的 ranges 排序与选取接口。它们同样遵守上述借用规则。

## 支持范围

- `<ranges>` 提供 begin、end、size、ssize、empty、distance、iterator_t、sentinel_t、borrowed_iterator_t、enable_borrowed_range 和 dangling。只接受有界内建数组或有成员 begin 和 end 的区间。size 还要求成员 size 或已知数组长度。begin 和 end 拒绝非借用的临时所有者。
- `subrange(first, last)` 保存迭代器和哨兵，`subrange(range)` 也可以接收左值或临时借用视图。拒绝临时所有者。提供 begin、end、empty、布尔检查和 front。首尾同型的双向迭代器支持 back，指针或其反向迭代器支持下标和同类端点间的 size，普通指针还支持 data。仅在非空时使用 front、back，下标必须在范围内。支持按值分解，未实现自选大小存储和完整的元组接口。
- `range_reference_t<R>` 表示迭代器解引用结果，`range_value_t<R>` 去掉其引用和顶层 const，`range_difference_t<R>` 和 `range_size_t<R>` 分别取测距和长度结果的类型。例子见 compiler/tests/corpus/views/ranges_access.cpp。
- 迭代器须能解引用、前置递增并与哨兵比较。脚本库按可复制迭代器设计，选择最值还须允许保留较早的位置。指针末端须指向同类型元素，允许 const 差异，也可以提供单独的哨兵类。
- 比较对象 less、greater、less_equal、greater_equal、equal_to、not_equal_to 复用 `<functional>` 中的透明版本。脚本库检查所用表达式，未实现完整的概念约束、依赖自由函数的区间发现、视图管道或通用迭代器适配器。
- 对照用例位于 compiler/tests/corpus/modern/ranges_*.cpp。compiler/tests/cli.py 还检查临时所有者的解引用、临时对象的 begin 和越权写入只读元素。
