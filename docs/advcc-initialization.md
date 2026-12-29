# advcc 的列表初始化和数值转换

花括号中的每个实参或聚合元素在选定形参、成员或数组元素类型后检查。构造函数存在重载时，先按重载规则选择，再对选中的签名检查窄化。显式转换和圆括号初始化仍使用各自的转换规则。

```cpp
struct Cost { unsigned mana; double score; bool ready; };
int decide(int used) {
    const int base = 4;
    Cost c{base + 1, 0x1p20, true};
    if (used < 0) return 0;
    c.mana = {static_cast<unsigned>(used)};
    return int(c.mana);
}
```

## 64 位单元下的检查

| 源与目标 | 花括号的规则 |
| --- | --- |
| double 到整数或 bool | 拒绝，包括数值恰好是整数的情形 |
| 指针到 bool | 拒绝。可先写 `p != nullptr` |
| 有符号与无符号整数互转 | 仅允许常量表达式，且在目标类型的范围内 |
| 整数到 bool | 仅允许常量 0 和 1 |
| 整数到 double | 仅允许能由 binary64 精确表示的常量。去掉绝对值末尾的零位后，有效位数不得超过 53 |
| 整数直接列表初始化固定底层类型的枚举 | 先检查底层整数类型。作用域枚举省略底层类型时使用 int |

脚本中的 int 和 char 算术都使用有符号 64 位。宿主的 char 宽度与脚本不同。数值转换对照时使用范围相同的 long long 和 unsigned long long，或把输入限制在共有范围内。

`9007199254740993LL` 在 double 中不能精确表示，`9007199254740994LL` 可以。正负数按无符号幅值计算，覆盖 INT64_MIN。对 `0xffffffffffffffffULL`，本机 GCC 13 给出窄化诊断，Clang 18 接受。advcc 在这个边界坚持精确表示规则，单独设拒绝测试。

## 作用域和验证

局部 const 整数在初始化式可常量求值时保留该值和声明身份。运行期仍可以取得它的地址。内部同名变量会遮住外部常量。执行 consteval 时，形参在一次调用里恰好取到了小值，不能因此满足列表初始化的常量表达式要求。常量求值器不能验证的转换会保守拒绝，可先用检查和显式转换表明意图。

正例与跨编译器拒绝用例在 compiler/tests/corpus/narrowing。对 reject.cpp 依次定义 REJECT_CASE 为 1 到 30 可独立复查拒绝路径。默认不定义时作为普通程序参加数值差分。

## 类之间的用户定义转换

```cpp
struct Action { int slot; };
struct Choice {
    int selected;
    constexpr operator Action() const { return {selected}; }
};
struct View {
    Action current;
    constexpr operator Action&() { return current; }
};
constexpr Action first = Choice{2};
```

用 Choice 初始化 Action、把它传给按值形参或从返回 Action 的函数返回时，可以通过转换函数直接构造目标。相同类型的纯右值省略复制，允许目标禁用复制和移动。转换结果是引用时，绑定引用保留原对象的身份，例如把 View 绑定给 Action& 后可以改写 current。用引用结果构造副本时仍会检查复制或移动构造函数。结果是派生对象时，引用调整到目标基类子对象，按值转换则只取目标部分。

遇到构造函数和转换函数都可用的情况，比较构造函数首个实参与转换函数接收对象的绑定质量。直接初始化时同等匹配的构造函数优先。隐式初始化会排除 explicit 候选，同样好的两个非模板候选可能形成歧义。列表初始化先处理匹配的 std::initializer_list 构造函数。聚合类型的花括号仍优先按成员初始化。一次隐式转换不串联两个用户定义转换。

两个不同类作为条件表达式分支时，先分别检查到对方类型的转换。只有一个方向可行时选择该方向，能直接绑定到另一分支的引用就保留对应的值类别。运行时只执行选中分支所需的转换。转换函数可以通过非首基类调用，也可以在运行时虚派发。

对照了 245 个小程序，覆盖引用限定、只读性、显式转换、来源对象的值类别以及构造函数竞争。GCC 13 和 Clang 18 在 229 个程序上一致。其余 16 个涉及显式转换与引用绑定、按值和引用候选并存、单元素列表初始化等差异，当前采用 Clang 18 的结果。复杂的多层重载排序仍按脚本方言支持的候选范围处理。

样例在 compiler/tests/corpus/conversions/record_*.cpp 和 compiler/tests/corpus/constant_conversions/record*.cpp。

### 不同类型的条件表达式

只要有一侧是类，两个分支都会尝试转换到对方类型。可隐式转成 int 的代理对象与整数可以放在任一侧。能从 int 隐式构造的类也支持相反方向。如果这两种转换同时成立，编译器报告歧义。能直接返回 int& 的代理与 int 左值可共同产生可写的左值。两个类都只能转换到标量时，先找出各自唯一的隐式标量转换，再取公共数值或指针类型。

在 140 组交换分支、改变转换函数返回类型和构造函数的对照程序中，GCC 13、Clang 18 和 advcc 的结果相同。另一个差异是返回 int* 的转换函数与 nullptr。advcc 和 Clang 18、21 接受这种组合，GCC 13 拒绝。需要在这些编译器间通用时，可在空分支使用 static_cast<int*>(nullptr)。

类纯右值保留顶层 const，因而可以在按右值引用重载时选中 `const T&&`。当转换函数返回指针引用且另一分支仅增加兼容的 const 限定时，结果仍可引用原指针槽，之后对指针的修改依然可见。回归见 compiler/tests/corpus/conversions/conditional_qualified.cpp 和 compiler/tests/corpus/conversions/conditional_pointer.cpp。额外核对了 540 组类和标量、396 组指针的条件表达式类型，GCC 13 与 Clang 18 一致的 890 组均匹配。其余组合在基类引用、空指针或转换结果的值类别上存在宿主差异。

## 聚合对象的引用成员

用花括号直接把临时对象绑定到聚合对象的引用成员时，临时对象可以一直存活到聚合对象销毁。引用到临时对象的普通字段或基类时，保留完整对象。嵌套聚合对象和聚合数组也遵循这一规则，按构造的相反顺序清理临时对象。静态对象需要的临时存储放入模块的全局区，构造函数取得的 this 指向最终位置。

复制聚合对象时，引用仍指向同一处，副本不会延长原对象的寿命。圆括号聚合初始化、new 初始化及通过函数返回引用也不提供这种延长。在初始化表达式结束后，使用这些已经悬空的引用属于未定义行为。脚本运行时不追踪所有引用的有效期。

正例见 compiler/tests/corpus/lifetime/reference_members.cpp 和 compiler/tests/corpus/lifetime/reference_static.cpp。compiler/tests/corpus/modern/reference_parentheses.cpp 用析构计数验证不同的结束时机，避免读取已经悬空的引用。

## 条件表达式和引用转换

若 `?:` 直接选出临时对象的字段或基类，绑定引用可以延长所选对象的寿命。嵌套选择、静态引用和聚合对象的引用成员也遵循这一规则。未选中的分支不构造对象。静态引用通过 `static_cast<const int&>` 等表达式绑定临时值时，离开初始化函数后仍能读到原值。

通过函数调用或指针间接访问得到的引用不享有这种延长。GCC 13 与 Clang 18 对部分连续强转、取址后立即解引用的组合结果不同。脚本按 Clang 18 的行为处理，专用回归在 compiler/tests/cpp_test.cpp。三方对照见 compiler/tests/corpus/lifetime/conditional_references.cpp、compiler/tests/corpus/lifetime/cast_static.cpp 和 compiler/tests/corpus/constant_references/reference_selection.cpp。

## 用花括号绑定数组引用

若花括号中只有一个同类型数组，函数参数、构造函数成员初始化、聚合字段和局部引用都直接绑定到原对象。能否加入 const、绑定右值仍取决于引用类型。已知上界的数组引用还可用元素列表创建临时数组。构造函数内直接绑定到临时数组不能让它在构造结束后继续存活。

compiler/tests/corpus/arrays/reference_list.cpp、compiler/tests/corpus/arrays/reference_matrix.cpp 和 compiler/tests/corpus/tuple/array_reference.cpp 覆盖同一数组的不同视图、嵌套数组、常量求值、按引用保存及带副作用的初始化。348 个组合中 GCC 13 和 Clang 18 对 318 个意见相同。其余 30 个通过构造函数保存临时数组并在构造后访问，常量求值采用 Clang 的拒绝结果。
