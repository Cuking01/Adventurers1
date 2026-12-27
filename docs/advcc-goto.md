# advcc 的 goto 和函数内标签

在多重循环中已经找到目标时，可以直接跳到外层的公共处理位置。以下代码选取第一个有足够行动点的组合。

~~~cpp
int main() {
    int points[]{4, 9};
    int cost[]{11, 7};
    int choice = -1;
    for (int i = 0; i < 2; ++i) {
        for (int j = 0; j < 2; ++j) {
            if (points[i] < cost[j]) continue;
            choice = i * 10 + j;
            goto selected;
        }
    }
selected:
    return choice;
}
~~~

## 跳转范围

标签在当前函数内有效，只能定义一次。允许前向跳转、反向跳转、连续多个标签，以及 C++23 的块尾标签。函数、成员函数、Lambda 调用运算符各自拥有独立的标签集合。标签名可以和局部变量同名。目标必须是源码中的标识符，不能从表达式计算地址。

进入目标位置时，需要初始化的局部对象都必须已在源位置生效。跳过带初始化器的自动变量、引用或结构化绑定会报错。不能从外部跳入依赖控制头声明的循环体、分支或 switch，也不能跳过范围 for 的范围对象、迭代器和当前元素。可以跳过没有初始化器的标量和标量数组，但读取前仍须赋值。显式类型的非引用静态对象可以跨过，已有的静态初始化规则不变。

目前保守拒绝跨过无初始化器的局部类对象、含类元素的数组、静态引用以及类型尚待推导的静态变量。编译器不尝试证明这类声明是否可以安全跳过。

每个 if constexpr 或 if consteval 的分支有独立的跳转范围。可以从分支内跳出，不能从外部跳入或在两支之间跳转。外层 switch 的 case 或 default 也不能置于这样的分支内，分支自己包含的 switch 可以正常使用。编译器会检查未选择分支中已经解析的标签。常量求值允许经过标签，实际执行 goto 会报错。

## 析构和执行预算

跳转时，离开生命周期的对象按构造的逆序析构。即使源和目标在同一对花括号里，反向跳到声明之前也会先析构该变量。控制流再次经过声明时会重新初始化。目标处仍处在生命周期内的对象继续使用原来的实例。此规则同样适用于延长了生命周期的临时对象和循环条件变量。

前端按声明和控制头建立嵌套区域。标签的区域须包含跳转源的区域。生成跳转时，编译器保留目标区域已有的析构项，按逆序执行其余清理，再跳到目标基本块。不会移动初始化或析构调用。允许跳过声明的变量，其固定存储地址可在函数入口计算。

goto 生成普通控制流，仍受 VM 指令预算约束。自跳转的空循环也会耗尽预算。

## 验证位置

- compiler/tests/corpus/goto
- compiler/tests/corpus/cpp23/goto_end.cpp
- compiler/tests/corpus/cpp23/goto_untaken.cpp
- compiler/tests/corpus/cpp23/goto_consteval.cpp
- compiler/tests/corpus/cpp23/goto_switch.cpp
- compiler/tests/diagnostics_test.cpp
