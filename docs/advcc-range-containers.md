# advcc 范围构造和容器收集

使用 C++23 的范围接口，可以把惰性视图一次性收集到容器，也可以把输入追加到已有容器。用法见 compiler/tests/corpus/range_containers。脚本示例使用全局分配函数，链接时提供 -lnew 或替换实现。

```cpp
#include <queue>
#include <ranges>
#include <vector>

int main() {
    int numbers[] = {2, 9, 4, 1};
    auto odd = numbers | std::views::filter([](int n) { return n % 2 != 0; });
    auto values = odd | std::ranges::to<std::vector<int>>();
    std::priority_queue<int> pending(std::from_range, values);
    pending.push_range(std::views::iota(12, 16));
    return pending.top();
}
```

## 接口

| 类型 | 支持方式 |
|---|---|
| vector、inplace_vector | from_range 构造、assign_range、append_range、insert_range |
| deque | 同上，另有 prepend_range |
| string | 同 vector，另有 replace_with_range |
| map、set、unordered_map、unordered_set | from_range 构造、insert_range，允许传入比较器或桶数、散列和相等判断 |
| stack、queue、priority_queue | from_range 构造、push_range，优先队列允许传入比较器 |

这些成员由各容器自己的头文件提供。额外包含 ranges 后可使用 ranges::to、惰性视图和管道。vector、deque、stack、queue、priority_queue 可以由输入范围推导元素类型。set 和 map 在使用默认比较器时也能从范围推导元素或键值类型。传入自定义比较器时写出完整的 set 或 map 类型。容器没有 Allocator 参数。

## 构造顺序

ranges::to<C>(source, args...) 先尝试普通构造，再尝试 from_range 标签构造和同型迭代器对。直接转换同类型的右值容器可以接管原有存储。需要逐个追加时，有 size 和 reserve 接口便预留容量，按顺序尝试 emplace_back、push_back、emplace_hint、insert。

对嵌套范围，输入行不能隐式转换为目标行时，先根据目标元素类型逐行收集。外层转换通过 ref_view 借用输入，整个过程在 to 返回前完成。因此即使输入本身是只能移动的 owning_view，也能直接传入它的左值和常量引用。示例见 compiler/tests/corpus/range_containers/nested_owner.cpp。

`source | ranges::to<C>()` 可以放在过滤、映射等视图的末尾。传入的比较器等附加参数按值保存在闭包里，重复应用可复用它们。仅可移动的参数应将整个闭包作为右值传给管道。

省略元素类型的 `ranges::to<std::vector>(source)` 与 `source | ranges::to<std::set>()` 按 range_value_t 选定元素类型。map 和 unordered_map 从元素的 first_type 和 second_type 取出键值类型，并去掉键上的顶层 const。这个简化推导适用于默认模板参数，传入比较器等额外参数时写出完整目标类型。

## 约束与费用

- 保证来源与目的容器分离。构造右值容器和移动元素是两种操作，逐个移出元素时使用移动迭代器。
- vector 在已知大小的追加和插入前检查剩余容量。inplace_vector 的容量由模板参数指定。两者仍沿用原有越界与溢出故障规则。
- map 和 unordered_map 接收来自 `pair<Key, V>` 的右值时先查键，再原地构造节点。这样只可移动的键也能与 unique_ptr 等值一起移入容器。向移动迭代器提供的来源应保留非 const 键，示例见 compiler/tests/corpus/range_containers/owned_keys.cpp。
- deque 从前端插入时保留原有元素地址，只翻转新加入的前缀。priority_queue 批量追加后统一建堆一次。
- string 把字符范围中的每个位置都计入长度。直接传入字符数组会保留数组末尾已有的零字符，并另外补上终止零。若要常规的字符串长度，传入 string_view。一般视图先写入临时字符串以保留读取顺序，连续字符来源使用原有区间编辑路径。
- 支持数组和具有 begin、end 成员的范围。容器和视图的泛型约束仍有简化，不能假设所有自定义范围的替换失败都能在重载决议阶段识别。

## 复查

compiler/tests/corpus/range_containers/README.md 标注了四个 libc++ 用例的来源和改编点。原生标准库缺少 C++23 接口时使用迭代器或普通循环作为参考，原生编译器加载脚本头与 advcc 直接执行范围接口。fixed.cpp 额外检查不同类型的结束哨兵和定长存储。
