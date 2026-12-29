# advcc 动态字符串

`<string>` 提供 `std::string`，即 `std::basic_string<char>`。用到动态分配时链接 `-lnew` 或自行实现全局标量分配和释放。只读切片见 docs/advcc-string-view.md。

```cpp
#include <string>

int decide() {
    std::string name = "阳光加冰";
    name.replace(0, 2, "二");
    return name.size() == 3 && name.substr(1) == "加冰";
}
```

字符布局与 `char[]` 一致。一个 VM 单元保存一个 Unicode 标量，索引返回实际的字符引用。字符按顺序存放，末尾保证有一个不计入长度的零字符。传入独立长度可以保留内嵌零。按标量计数时，组合字符可能占用多个位置。

- 对象保存数据指针、有效长度和容量。零容量时共享零终止符，不分配短字符串缓冲区。自动扩容取原容量的 1.5 倍向上取整或所需长度的较大者。
- 复制创建独立内容，移动转移存储。支持双向遍历、切片、比较、查找、拼接、替换和整数 to_string。暂不提供浮点格式化、其他字符类型特化或 Allocator 参数。
- 允许源片段来自当前字符串。assign、append、insert 和 replace 接受一对输入迭代器，也支持字符列表。普通字符指针直接进入区间编辑，反向或单遍迭代器先存副本。扩容后旧地址会失效，缩放和插入也可能使旧视图对应的字符失效或变化。
- std::erase、std::erase_if 原地移除匹配的字符，返回移除数并保留其余字符的相对顺序。
- `at` 越界和指定位置超出长度的编辑触发 TRAP 9。分配失败触发 TRAP 2。

对应验证位于 compiler/tests/corpus/string。
