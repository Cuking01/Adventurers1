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

- 包含 span 后，内建数组和 std::array 都可以直接初始化视图，元素类型需显式写出。也可以使用 `std::span<T>(first, count)` 或 `std::span<T>(first, last)`。指针对描述同一数组中的左闭右开区间，允许相等。
- `std::span<T, N>` 的 extent 为 N，`std::span<T>` 的 extent 为 std::dynamic_extent。动态长度及固定零长度的视图允许默认构造，初始为空。固定长度可以转换为动态长度。动态长度转为固定长度时，调用方必须保证实际长度相符。脚本库暂未强制该转换显式书写。为兼容原生 C++20，请用 `std::span<int, 3> fixed(view)` 这样的直接初始化。
- `const std::span<T>` 固定视图自身，指向的 T 仍可写。`std::span<const T>` 提供只读访问。内建数组、std::array 和可写视图都可以直接传给形参类型为 `std::span<const T>` 的函数。
- first(n)、last(n)、subspan(offset) 和 subspan(offset, n) 返回动态长度的视图。`first<N>()`、`last<N>()` 和 `subspan<I, N>()` 返回长度为 N 的视图。`subspan<I>()` 在原长度固定时返回长度为原长度减 I 的视图，在原长度动态时仍为动态长度。
- 所有切片保留元素的 const 限定。偏移和长度必须落在原区间内，允许从末尾取空切片。编译器会拒绝已知长度不匹配的数组构造、固定长度之间的错误转换和固定长度视图上越界的模板切片。
- size() 以元素计数，size_bytes() 在脚本里等于 size() 乘 sizeof(T)，单位是 64 位 VM 单元。front()、back() 和下标访问均要求对应元素存在。视图不自动检查边界，调用方必须先验证脚本外部提供的长度和下标。
- 在函数中返回局部数组的视图会留下失效的地址。对全局数组或调用方传入的有效数组切片后可以返回，但不能超过所有者的生命周期。对 initializer_list 的视图同样不会延长其底层数组寿命。

## 数组和迭代器

array 头支持 std::array 的常用成员类型别名、max_size、fill 和逐元素 swap。交换两个数组后，旧视图仍指向原来的存储位置，读取到该位置交换后的值。零长度特化不构造任何元素，允许遍历、查询长度和空操作，不能访问元素。

iterator 头为内建数组、std::array、std::span 和 std::initializer_list 提供 begin、end、cbegin、cend、size、ssize、empty 和 data。ssize 返回带符号长度。distance、advance、next、prev 面向随机访问迭代器，移动后的迭代器必须仍在所属区间内或恰好位于尾后。

algorithm 头增加 find_if_not、copy_n、swap_ranges 和 equal。copy_n 和 swap_ranges 返回写入或交换后的尾迭代器。交换区间不能重叠。equal 可以将两对迭代器传入以检查长度和元素，也可以只传第二个区间的起点，此时须保证它足够长。两种形式都可以在末尾传入二元谓词。

## 验证

compiler/tests/corpus/views 使用 C++20，与 GCC、Clang 的标准库核对。独立验证脚本库时，给原生编译器附加 `-nostdinc++ -Icompiler/stdlib`。对照用例使用 sizeof 比例判断长度，避免依赖宿主整数宽度和空数组 data() 的具体取值。
