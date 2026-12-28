# advcc 连续容器

`<vector>` 提供 `std::vector<T>`，可跨多次决策保留堆存储。`<inplace_vector>` 提供 `std::inplace_vector<T, N>`，适合最多五个候选行动这类容量已知的集合。两者共享 compiler/stdlib/__adv_vector 的实现，迭代器是原生指针。

~~~cpp
#include <vector>
#include <inplace_vector>

std::vector<int> history;

int decide(int observation) {
    history.push_back(observation);
    std::inplace_vector<int, 5> recent;
    for (unsigned i = history.size(); i && recent.size() < recent.capacity(); --i)
        recent.push_back(history[i - 1]);
    return recent.back();
}
~~~

动态版本使用全局标量分配和释放运算符。默认实现通过 `-lnew` 提供，也可用普通翻译单元替换，见 docs/advcc-allocator.md。固定版本只在对象内部构造有效元素。若元素本身无需动态分配，可省略 `-lnew`。局部固定容器的完整存储计入栈帧，容量为零时不能插入。

## 常用操作

| 类别 | 接口 |
|---|---|
| 初始化 | 默认、数量、数量与填充值、迭代器对、初始化列表、复制和移动 |
| 赋值 | 复制、移动、初始化列表、assign |
| 访问 | data、front、back、operator[]、at |
| 迭代 | begin、end、cbegin、cend 和对应的反向接口 |
| 容量 | size、capacity、max_size、empty、reserve、resize、shrink_to_fit |
| 修改 | emplace_back、push_back、pop_back、emplace、insert、erase、clear、swap |
| 非成员 | swap、六种比较、erase、erase_if |
| 固定版本 | try_emplace_back、try_push_back，容量已满返回 nullptr，否则返回新元素地址 |

动态版本自身占三个单元。自动扩容时取所需容量与当前容量乘 1.5 向上取整的较大值，受 max_size 限制。逐个追加的初始容量序列为 1、2、3、5、8、12。reserve 按指定容量申请，clear 保留已有容量，shrink_to_fit 收缩到当前长度。扩容期间需要同时容纳两块存储。max_size 表示寻址上限，实际能申请多少取决于堆余量和碎片。

重新分配会使原有元素指针和迭代器失效。原地插入和移除时不要继续使用修改位置及其之后的旧迭代器。允许 `v.push_back(v[0])` 和 `v.resize(n, v.back())` 这样的元素引用。区间形式的 insert 和 assign 要求输入来自其他存储。移动动态容器会转移存储并清空源容器。固定版本逐元素移动，源容器保留长度。

## 边界

- at 越界触发 TRAP 9。普通插入超过固定容量、请求超出容量上限或分配返回空指针触发 TRAP 2。try 系列只处理容量不足，元素构造中的 VM 故障仍会终止实例。
- operator[] 不检查边界。调用者须保证迭代器有效，在非空容器上调用 front、back、pop_back。
- 暂无 Allocator 模板参数、类型推导指引或 bool 位压缩特化。按需提供显式模板参数。固定版本的 capacity 通过实例调用。
- 用例位于 compiler/tests/corpus/vector、compiler/tests/cli.py 和 compiler/tests/targets/vectors.cpp。原生工具链缺少 inplace_vector 时，固定容器的共有操作用原生 vector 对照，容量限制和无堆运行另测。
