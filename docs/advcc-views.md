# advcc 连续数据视图

用 std::array 保存固定长度的数据，用 std::span 把其中一段传给函数。脚本库的 span 保存首地址和元素个数，固定长度和动态长度版本都占两个 VM 单元。复制和切片只复制视图，不分配堆内存。所有引用视图的代码执行完之前，原始数据必须一直有效。

~~~cpp
#include <algorithm>
#include <array>
#include <span>

int weakest(std::span<const int> hp) {
    if (hp.empty()) return -1;
    auto target = std::min_element(hp.begin(), hp.end());
    return target - hp.begin();
}

int main() {
    std::array<int, 5> hp{60, 12, 9, 40, 30};
    std::span<int, 5> team(hp);
    auto front = team.first<3>();
    front[2] += 5;
    return weakest(front);
}
~~~

这段程序返回 1。front[2] 写入后，原数组中的生命值为 14。传给 weakest 的视图只允许读，前三个元素中最小的是站位 1 的 12。

## 创建和切片

- 包含 span 后，内建数组和 std::array 都可以直接初始化视图。可以显式写出元素类型，也可以用 `std::span team(hp)` 推导元素类型和固定长度。也可以使用 `std::span<T>(first, count)` 或 `std::span<T>(first, last)`。指针对描述同一数组中的左闭右开区间，允许相等。
- `std::span<T, N>` 的 extent 为 N，`std::span<T>` 的 extent 为 std::dynamic_extent。动态长度及固定零长度的视图允许默认构造，初始为空。固定长度可以转换为动态长度。动态长度转为固定长度时，调用方必须保证实际长度相符，并使用 `std::span<int, 3> fixed(view)` 这样的直接初始化。固定长度的指针加数量或指针对构造也要求显式写出。此前允许的隐式转换现按 C++20 规则拒绝。
- 已知长度的数组、array 和 span 必须与固定目标长度相符。构造允许为元素添加 const，不能去掉 const，也不能把派生类的连续存储当作基类数组。约束参与重载选择和 `std::is_constructible` 等查询，示例见 compiler/tests/corpus/views/span_constraints.cpp。
- `const std::span<T>` 固定视图自身，指向的 T 仍可写。`std::span<const T>` 提供只读访问。内建数组、std::array 和可写视图都可以直接传给形参类型为 `std::span<const T>` 的函数。
- first(n)、last(n)、subspan(offset) 和 subspan(offset, n) 返回动态长度的视图。`first<N>()`、`last<N>()` 和 `subspan<I, N>()` 返回长度为 N 的视图。`subspan<I>()` 在原长度固定时返回长度为原长度减 I 的视图，在原长度动态时仍为动态长度。
- 所有切片保留元素的 const 限定。偏移和长度必须落在原区间内，允许从末尾取空切片。编译器会拒绝已知长度不匹配的数组构造、固定长度之间的错误转换和固定长度视图上越界的模板切片。
- size() 以元素计数，size_bytes() 在脚本里等于 size() 乘 sizeof(T)，单位是 64 位 VM 单元。front()、back() 和下标访问均要求对应元素存在。视图不自动检查边界，调用方必须先验证脚本外部提供的长度和下标。
- 在函数中返回局部数组的视图会留下失效的地址。对全局数组或调用方传入的有效数组切片后可以返回，但不能超过所有者的生命周期。对 initializer_list 的视图同样不会延长其底层数组寿命。

## 从连续区间构造

除了内建数组和 array，还可以把 string_view、具名 initializer_list 和指针形式的 subrange 传给 span。例如取出同一计时值的所有行动，再逐项修改。

~~~cpp
#include <algorithm>
#include <span>

struct Action { int tick; int power; };

int main() {
    Action queue[] = {{1, 3}, {2, 5}, {2, 7}, {3, 2}};
    std::span active(std::ranges::equal_range(queue, 2, {}, &Action::tick));
    for (auto& action : active) ++action.power;
    return queue[1].power + queue[2].power;
}
~~~

结果是 14。equal_range 返回的临时 subrange 可以马上销毁，元素由 queue 保存。反向迭代器无法按地址递增顺序描述原存储，不可用于构造 span。

- 自定义区间须提供 begin、end 和 size 成员。前两者返回指向相同元素类型的原生指针，允许两端的 const 限定不同。实际元素权限和推导结果取决于首指针。size 应返回区间内元素个数。
- 对拥有存储的自定义对象，写入视图只能取自左值。兼容 C++20 的只读视图允许绑定临时对象，不能在所有者销毁后使用。长期保存视图时，应另行保留原数组或容器。
- `std::span chars(text.substr(i))` 从 string_view 的片段推导出 `std::span<const char>`。可以用 `std::string_view(chars.data(), chars.size())` 恢复片段。此转换保留中间的零字符，不要求末尾补零。

## 数组和迭代器

array 头支持 std::array 的常用成员类型别名、max_size、fill 和逐元素 swap。交换两个数组后，旧视图仍指向原来的存储位置，读取到该位置交换后的值。零长度特化不构造任何元素，允许遍历、查询长度和空操作，不能访问元素。

iterator 头提供 begin、end、cbegin、cend、size、ssize、empty 和 data。支持内建数组、std::array、std::span、std::string_view、std::initializer_list，以及具有相应成员的 subrange 和自定义区间。ssize 返回带符号长度。

- `std::begin(team)` 与 `std::data(team)` 采用成员返回类型，保留 const 限定。`std::cbegin(team)` 通过只读对象访问成员。只读 span 本身仍可指向可修改的元素。
- 自定义区间只需实现实际使用的成员。调用 `std::empty(team)` 需要能在只读对象上调用 empty 成员。只有首尾位置时可使用 `std::ranges::empty(team)`。
- 普通 `std::begin` 可以绑定临时所有者。不要在其销毁后保留迭代器或指针。需要静态检查时，可使用 `std::ranges::begin` 和 `std::ranges::data`。
- 用例见 compiler/tests/corpus/views/iterator_members.cpp、compiler/tests/corpus/views/iterator_arrays.cpp 和 compiler/tests/corpus/views/iterator_detection.cpp。

distance、advance、next、prev 对指针及其反向迭代器使用常数次运算，普通前向迭代器逐项递增。后退要求双向迭代器。移动后必须仍在所属区间内或恰好位于尾后。需要限定步数和终点时，可使用 docs/advcc-range-queries.md 中带边界的移动接口。

algorithm 头增加 find_if_not、copy_n、swap_ranges 和 equal。copy_n 和 swap_ranges 返回写入或交换后的尾迭代器。交换区间不能重叠。equal 可以将两对迭代器传入以检查长度和元素，也可以只传第二个区间的起点，此时须保证它足够长。两种形式都可以在末尾传入二元谓词。

## 反向遍历

`std::array`、`std::span` 和 `std::string_view` 都有 rbegin 和 rend。包含 iterator 后，也可以对这些区间、内建数组和具名 initializer_list 使用 `std::rbegin`、`std::rend`、`std::crbegin` 和 `std::crend`。

例如按相反的顺序查找最后出现的有效站位。

~~~cpp
#include <algorithm>
#include <iterator>

int main() {
    int slots[] = {4, 0, 7, 0};
    auto pos = std::find_if(std::rbegin(slots), std::rend(slots),
                            [](int slot) { return slot != 0; });
    if (pos == std::rend(slots)) return -1;
    return pos.base() - std::begin(slots) - 1;
}
~~~

结果是 2。反向迭代器的 `base()` 指向当前元素之后的正向位置，rbegin 保存 end，rend 保存 begin。`std::make_reverse_iterator(last)` 从任意有效端点构造反向迭代器。空区间首尾相等，构造、比较、测距和移动零步时不会访问元素。只有可解引用时才可以读取或写入元素。

- array 的 crbegin、crend 和只读对象返回只读反向迭代器。string_view 始终只读。对 span，`const std::span<T>` 的 rbegin 仍可写入 T，要限制写入请传 `std::span<const T>`。
- `std::reverse_iterator` 支持前后移动、比较和 base。指针作为底层迭代器时还可以加减偏移、下标访问和计算两个位置的距离。箭头访问取得所指对象的实际地址。脚本库面向解引用得到元素左值的迭代器，未覆盖复杂代理和完整的迭代器类别推导。
- 普通迭代器函数不保留容器或视图的存储。不要把临时所有者的 rbegin 保存到下一条语句。对带成员投影的查询，见 docs/advcc-range-queries.md。

## 验证

compiler/tests/corpus/views 使用 C++20，与 GCC、Clang 的标准库核对。独立验证脚本库时，给原生编译器附加 `-nostdinc++ -Icompiler/stdlib`。对照用例使用 sizeof 比例判断长度，避免依赖宿主整数宽度和空数组 data() 的具体取值。
