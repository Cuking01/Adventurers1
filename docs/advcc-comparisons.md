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

关系运算符同时考虑直接重载、(lhs <=> rhs) op 0 和 0 op (rhs <=> lhs)。相等和不等也可改写到 operator==。选择重载时把每个形参（包括隐式对象）对应回原表达式中的操作数，先比较转换等级和模板特化程度。其余条件相同时优先直接重载，其次是未交换左右的重写。选中重写的 operator== 必须按值返回 bool。直接调用的 operator== 不受此限制。

按照 WG21 P2468R2 的匹配规则，如果同一查找范围有对应的 operator!= 声明，就不从这份 operator== 生成重写候选。成员看对象类型中的查找结果，包括继承和 using 引入的方法。非成员看所属命名空间和调用点之前的 using 声明。using 指令不参与这次匹配。被删除的声明也能阻止重写。

常量求值和 IR 生成共用选择过程，只有胜出的候选才执行实参转换。脚本固定先求左侧并准备它的参数，再求右侧。比如 a == get(a) 最终选中右侧的成员时，按值传入的 a 已经完成复制，按引用传入的 a 可以看到 get 的修改。这里的求值次序是脚本约定，移植到宿主 C++ 时避免依赖它。

## 当前边界

- 以上统一排名适用于用户声明的候选。没有可行重载时才尝试内建比较，尚未完整模拟内建候选与用户定义转换的竞争。复杂的约束对应和多个继承路径上的匹配仍受通用重载与查找实现限制。
- 默认化主要支持上例的 const 成员签名。联合体和引用成员需手写比较，友元默认化、显式结果类型下仅凭 < 和 == 合成三路结果均未覆盖。
- 内建比较拒绝成员指针、函数指针、bool 与非 bool 混合、不兼容的对象指针。混合有符号和无符号的算术仍遵循脚本普通转换，未完整模拟 ISO C++ 的窄化诊断。
- std::compare_three_way 按可用的 <=> 推导结果，不额外要求标准库的全部比较概念。暂未提供三种 order 定制点和 fallback 家族。

## 验证

compiler/tests/corpus/modern/order_categories.cpp 和同目录 three_way、rewrite 系列覆盖比较类别、无序值、指针、枚举、重载选择、查找、数组、基类与短路。外部改编用例的来源及许可见 compiler/tests/corpus/clang_sema/README.md。

用至少两套宿主编译器校验接受、拒绝和选中的函数。宿主答案不一致的表达式独立计数。附加 --check-disagreements 会对这些表达式分别运行 advcc 的 O0、O1、O2，要求三档结果相同且至少有一个宿主给出该结果。拒绝表达式必须有相应的重载诊断，成功运行返回 0 不能代替拒绝诊断。这组检查单独报告，不计入宿主共识通过数。省略 --group comparisons 会同时验证普通运算符重载。

```sh
python3 compiler/tests/operator_differential.py --group comparisons --advcc build/advcc/advcc --cxx g++ --cxx clang++ --check-disagreements
```

规则参考 [P2468R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2022/p2468r2.html) 和 [over.match.oper](https://eel.is/c++draft/over.match.oper)。
