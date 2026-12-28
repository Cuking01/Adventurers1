# advcc 只读字符串视图

`<string_view>` 中的 `std::string_view` 用两个 VM 单元保存字符首地址和长度。复制、传参和切片都只复制视图。下例按分隔符拆出英雄与技能名，返回 1。

~~~cpp
#include <string_view>

int main() {
    std::string_view cmd = "冰棍/寒冰箭";
    auto cut = cmd.find('/');
    if (cut == cmd.npos) return 0;
    auto name = cmd.substr(0, cut);
    auto skill = cmd.substr(cut + 1);
    return name == "冰棍" && skill == "寒冰箭";
}
~~~

## 计数和生命周期

advcc 的一个 `char` 存一个 Unicode 标量。上例的分隔符在位置 2，原生 C++ 使用 UTF-8 执行字符集时则在字节位置 6。两边都能用 `find` 返回的位置切片，也能用 `sizeof("冰棍") - 1` 表示这个字面量的长度。比较按字符值逐个进行，不处理大小写、组合字符或 Unicode 规范化。

视图不延长数据的生命周期。可以返回指向字面量的视图，也可以返回指向调用方持有的字符数组的片段。不要返回指向局部数组的视图。修改原数组会改变视图读到的内容，已记录的长度保持不变。对字面量或生命周期覆盖整个脚本的常量数组，可以定义全局 `constexpr std::string_view`。

## 常用操作

- 默认构造得到空视图。单指针构造扫描到首个零字符，要求输入有效且有终止符。`std::string_view("hp\0mp", 5)` 显式指定长度，会保留中间的零字符。也可传入同一数组中按顺序排列的两个指针，取左闭右开区间。
- C++23 风格的显式区间构造可写成 `std::string_view word(chars)`。chars 可以是字符 array、span 或以字符指针为首尾的 subrange。视图保留整个区间，包含中间和末尾的零字符。传裸字符数组时，仍按单指针构造扫描到首个零字符。自定义区间须提供 begin、end 和 size 成员。转换规则和用例见 compiler/tests/corpus/cpp23/string_view_ranges.cpp。
- `size()` 和 `length()` 返回字符数。`data()` 指向的片段不保证以零结尾。`begin()`、`end()` 和范围循环提供只读访问。用 `rbegin()`、`rend()` 或 `crbegin()`、`crend()` 从末尾向前读取。用 `front()`、`back()` 前应先排除空视图，使用下标前要确保下标小于长度。
- `substr(pos, n)` 返回切片，`remove_prefix(n)` 和 `remove_suffix(n)` 缩短当前视图。`copy(dst, n, pos)` 将最多 n 个字符复制到不重叠且空间充足的缓冲区，返回实际数量，不追加终止符。
- 支持六个关系运算符。`compare` 可比较整个视图或指定片段，按结果的负、零、正判断顺序。`starts_with`、`ends_with` 和 C++23 的 `contains` 接受单个字符、字面量或视图。空串是任意视图的子串。
- `find` 和 `rfind` 搜索子串。`find_first_of`、`find_last_of` 查找属于给定集合的字符，两个对应的 `not_of` 版本查找集合外的字符。搜索失败返回 `std::string_view::npos`，应在进行偏移运算前检查。空子串可以匹配末尾，正向搜索从长度以外开始会失败，反向搜索从末尾开始向前匹配。

脚本库没有异常。起点超过长度时，`substr` 返回空视图，`copy` 返回 0，片段比较按空视图处理。移除的前缀或后缀过长时会截到实际长度。与原生 C++ 共用代码时，应确保这些位置和移除量有效。脚本库暂未提供 `at`、`char_traits` 或通用的 `basic_string_view` 模板。

单字符搜索最多扫描一次区间。查找子串时先判断首字符，命中后才比较剩余部分。字符集合为空或只有一个字符时也有单独处理。长度分别为 n 和 m 的任意子串或集合查找，最坏仍可能需要 O(nm) 次比较。

可以把切片起点和终点直接交给整数版 `std::from_chars`，见 docs/advcc-charconv.md。实现位于 compiler/stdlib/string_view。差分用例位于 compiler/tests/corpus/string_view，按 C++20 验证指针对构造、前后缀判断和查找。compiler/tests/corpus/cpp23/contains.cpp 验证包含判断。
