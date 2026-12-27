# advcc 脚本算法

compiler/stdlib/algorithm 和 compiler/stdlib/numeric 提供适合小队策略的算法。接口位于 std，传入内建数组的元素指针或 std::array 的迭代器。区间采用左闭右开形式 `[first, last)`，长度记为 n。

## 按预算选取行动

如果所有行动价值相同、消耗非负，可以先按消耗排序，计算每个前缀的总开销，再二分找出预算允许的最大数量。

```cpp
#include <algorithm>
#include <numeric>

int main() {
    int costs[] = {2, 7, 3, 6};
    int* end = costs + 4;
    std::sort(costs, end);
    std::partial_sum(costs, end, costs);
    return static_cast<int>(std::upper_bound(costs, end, 8) - costs);
}
```

排序并原地求和后，数组为 2、5、11、18。第一个大于 8 的元素位于下标 2，因此可以选两次行动。允许负消耗时，前缀和可能不再有序。

## 接口与开销

下表假定一次比较、回调和元素移动的成本固定。脚本中的循环、对象操作和回调均消耗 VM 指令预算。

| 接口 | 行为 | 时间 |
|---|---|---|
| sort、stable_sort | 原地排序，默认按小于关系，也可传比较器 | 已有序 O(n)，逆序 O(n²) |
| lower_bound、upper_bound | 分别返回第一个不排在键之前的位置、第一个排在键之后的位置 | O(log n) |
| binary_search | 检查是否存在与键等价的元素 | O(log n) |
| any_of、all_of、none_of | 依次测试谓词，得到答案即停止。空区间依次返回 false、true、true | 最多 n 次调用 |
| copy、copy_if | 依原顺序输出全部或满足条件的元素，返回输出尾迭代器 | O(n) |
| fill、fill_n | 用给定值填充区间或指定数量的元素。fill_n 返回填充后的尾迭代器，数量非正时直接返回起点 | O(n) |
| transform | 支持一元映射和两个区间的逐项组合，返回输出尾迭代器 | O(n) |
| reverse | 原地反转，奇数长度的中间元素保持原位 | 向下取整的 n/2 次交换 |
| partial_sum | 依次输出前缀累积值，默认相加。累积量使用输入元素类型 | O(n) |
| adjacent_difference | 先复制首项，之后输出当前项减前项。自定义运算按当前项、前项传参 | O(n) |

数值头文件还提供 iota、accumulate 和 inner_product，已有接口与其他脚本库边界见 docs/advcc-stdlib.md。

## 排序和查找

两个排序入口共用稳定插入排序，额外存放一个元素。每个严格逆序对只引起一次后移。短数组和接近有序的数组开销较小，长逆序数组可能耗尽单次预算。只需最优目标时，可直接使用 min_element 或 max_element。

平分时要保留站位顺序，请显式调用 stable_sort。脚本库的 sort 当前也保留平分顺序，换用原生库时不能依赖这一点。compiler/tests/corpus/algorithms/ranking.cpp 展示了捕获目标距离的泛型比较器。

比较器 `less(a, b)` 表示 a 严格排在 b 之前。两个方向都为假时视为等价。比较器要满足严格弱序，同一轮计算中排序依据应保持不变。分数可能为 NaN 时先规定这类分数排在何处。二分查找须使用与排序一致的顺序。异构键查找时，lower_bound 调用 `less(元素, 键)`，upper_bound 调用 `less(键, 元素)`，binary_search 需要两种调用均可用。

## 方言边界

- 排序和二分查找使用随机访问。排序要求能移动构造和移动赋值元素。reverse 用 std::swap 交换元素。
- 调用者保证输出缓冲区足够长，二元 transform 和 inner_product 的第二个区间至少有 n 个元素。copy 的输出起点不得位于输入区间内，copy_if 使用互不重叠的区间。
- transform、partial_sum 和 adjacent_difference 支持从输入起点原地写回。后两者也可传自定义二元运算，空区间直接返回输出起点。
- 当前按顺序执行，未提供并行执行策略或 ranges 接口。模板声明中的 constexpr 对常量求值的支持仍受前端限制。

## 验证

在仓库根目录运行。第一条命令用系统标准库建立 GCC 和 Clang 基线，再与 advcc 的三档优化对照。第二条命令让原生编译器只使用脚本头文件检查这些用例。

```sh
python3 compiler/tests/differential.py --suite algorithms --advcc build/advcc/advcc --cxx g++ --cxx clang++ --ubsan
g++ -std=c++17 -nostdinc++ -Icompiler/stdlib -fsyntax-only compiler/tests/corpus/algorithms/*.cpp
```
