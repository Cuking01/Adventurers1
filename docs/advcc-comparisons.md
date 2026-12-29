# 三路比较

脚本使用内建 <=> 或默认化的三路比较时先包含 <compare>。显式编写的重载可以独立返回整数。比较类别在 VM 中各占一个单元，没有新增指令或全局运行时服务。

## 比较类别

| 操作数 | 结果 |
|---|---|
| 同类型 bool、整数、同一枚举、可比较的对象指针 | std::strong_ordering |
| 浮点参与的算术比较 | std::partial_ordering |
| 自定义 operator<=> | 重载声明或推导出的返回类型 |
| 默认化的 auto operator<=> | 各子对象比较类别的公共类别，空记录为 std::strong_ordering |

<compare> 同时提供 std::weak_ordering、std::common_comparison_category_t、std::compare_three_way_result_t、std::compare_three_way 和 std::is_eq、is_neq、is_lt、is_lteq、is_gt、is_gteq。比较结果可以和字面量 0 比较，建议直接使用这些辅助函数或命名值。脚本把零实现为内部指针形参，也能接受部分空指针常量。

两侧表达式依脚本规则各求值一次。NaN 比较返回 partial_ordering::unordered，和 0 做相等或关系判断都为假。正负零相等。对无关对象的指针比较沿用 VM 的地址顺序，跨不同程序布局不保证一致。

## 默认比较与重写

```cpp
#include <compare>
struct Priority {
    int tier;
    int distance;
    auto operator<=>(const Priority&) const = default;
};
static_assert(Priority{2, 3} < Priority{2, 4});
```

先比较直接基类，再按声明顺序逐字段比较。内建数组按下标递增逐元素比较。首个不等或无序结果终止后续比较。没有自行声明相等运算符时，还会独立生成 operator==，使用各字段的相等运算。成员有自定义相等语义时，不会改用三路结果来替代。

查找优先尝试直接可行的重载。没有可行的关系运算符时，尝试 (lhs <=> rhs) op 0，再尝试 0 op (rhs <=> lhs)。相等和不等也可改写到 operator==。常量求值和 IR 生成按相同次序处理。

## 当前边界

- 直接候选优先。尚未把原始、重写与反向候选合到同一集合中比较转换等级。多方向重载若存在不同隐式转换，建议显式选定类型和调用方向。
- 默认化主要支持上例的 const 成员签名。联合体和引用成员需手写比较，友元默认化、显式结果类型下仅凭 < 和 == 合成三路结果均未覆盖。
- 内建比较拒绝成员指针、函数指针、bool 与非 bool 混合、不兼容的对象指针。混合有符号和无符号的算术仍遵循脚本普通转换，未完整模拟 ISO C++ 的窄化诊断。
- std::compare_three_way 按可用的 <=> 推导结果，不额外要求标准库的全部比较概念。暂未提供三种 order 定制点和 fallback 家族。

## 验证

compiler/tests/corpus/modern/order_categories.cpp 和同目录 three_way 系列覆盖比较类别、无序值、指针、枚举、重载、重写、数组、基类与短路。外部改编用例的来源及许可见 compiler/tests/corpus/clang_sema/README.md。
