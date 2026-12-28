# advcc 的花括号实参

策略里要在几个即时计算的分数中选最小值，可以直接写 `std::min({x, y, z})`。要把分数保留下来，再排序、换位或返回给调用方，可以用 `std::to_array<int>({x, y, z})` 建立独立数组。

```cpp
#include <algorithm>
#include <array>

constexpr int score(int x) {
    auto values = std::to_array({3, 6, x});
    auto limits = std::minmax({values[0], values[1], values[2]});
    return limits.second - limits.first;
}

static_assert(score(8) == 5);
int main() { return score(1); }
```

作为宿主对照时，`std::to_array` 使用 C++20。其余示例中的列表接口可用 C++17。

## 推导和选择

- `std::initializer_list<T>` 逐项推导 T。所有成功推导的结果必须一致。空列表不能提供元素类型，允许通过其他形参或显式模板实参指定 T。例如 `sum<int>({})` 可以调用接受空列表的 sum。
- `const T (&)[N]` 和 `T (&&)[N]` 还能从非空列表推导 N。多维数组按嵌套的花括号逐层推导，各行的推导长度必须一致。已知长度允许省略尾部元素，按数组初始化规则补齐。可写左值引用不能绑定临时数组。单独使用数组引用无需包含 initializer_list 头。
- 普通形参 `T`、`T&&` 从花括号本身得不到类型。若由其他实参确定 T，仍可按 T 初始化这个位置。局部声明 `auto list = {1, 2}` 遵循变量声明的列表推导规则，需引入 initializer_list 头。
- 候选相遇时，列表重载优先于标量和数组重载。两个列表重载按各自最差的元素转换排序。构造和类模板推导优先尝试接受整个列表的候选，无可行候选时再拆成独立实参。空花括号构造有默认构造函数的类时优先使用默认构造函数。
- 单个元素可以初始化聚合体的首个基类或字段。例如 `struct Turn { int n; };` 作为形参时可以直接传 `{2}`。这个转换会参与重载排序，已有对象 `t` 通过 `{t}` 传给同类型或可访问的基类引用时仍然指向原对象。模板实参需要由其他位置推导或显式指定。嵌套聚合建议每层都写花括号，如 `{{2}}`。
- 选定签名后进行窄化检查。`std::min({1, 2.5})` 会因推导冲突失败，`std::min<int>({1, 2.5})` 会因窄化失败，`std::min<double>({1, 2.5})` 可以调用。

## 求值和寿命

编译器先查看元素类型和左右值类别，选定重载后才按书写顺序求值，每个元素只执行一次。直接传给函数的隐藏数组存活至整个表达式结束，随后按逆序析构。直接初始化具名列表时，其底层数组保留至变量所在作用域结束。复制列表只复制地址和长度，不会延长底层数组的寿命。常量求值会拒绝通过已经失效的列表指针读元素。

聚合体用花括号直接初始化的列表成员跟随完整对象。这也适用于基类、数组元素，以及列表元素中再嵌套的列表。退出局部作用域时，先清理所属对象，再按构造逆序清理底层数组。圆括号聚合初始化、构造函数实参与普通调用参数中的临时列表只活到完整表达式结束。通过内置下标访问临时对象的数组成员，再直接绑定引用，会延长整个临时对象及其列表的寿命。先取得指针再索引没有这个效果。

`min`、`max` 和 `minmax` 的列表重载按值返回，可带比较器。前两者在并列时取第一次出现的元素，`minmax` 取第一个最小项与最后一个最大项。它们都要求列表非空。空列表没有元素可供复制，脚本在执行 `std::min<int>({})` 等调用时触发 VM trap 8。对可能为空的区间，可以先检查长度或使用 `min_element`、`max_element`、`minmax_element` 并检查尾迭代器。

## 静态存储

可在命名空间作用域和类的静态数据成员中声明非空的 `constexpr std::initializer_list<T>`，也可在函数内使用 `static constexpr`。用 `constexpr auto a = {1, 2}` 可以推导元素类型，空列表需要显式类型。C++20 的 `constinit` 允许之后修改视图。底层数组的元素仍然只读。

```cpp
#include <initializer_list>

constexpr auto turns = {2, 5, 8};
constexpr auto copy = turns;
constexpr auto last = copy.end() - 1;
static_assert(copy.begin() == turns.begin() && *last == 8);
constinit std::initializer_list<int> active = turns;
int main() { return active.begin()[1]; }
```

编译器把直接初始化形成的非空数组保存为内部常量，继续使用常量数组的存储预算和地址重定位规则。复制列表保留原地址。静态列表可以直接嵌套，元素也可以含静态对象指针、字符串和函数指针。纯编译期使用的数组无需分配 VM 全局单元，同一模块链接成两个实例时各实例拥有独立存储。

静态存储期的 `constexpr` 和 `constinit` 聚合体可通过花括号直接初始化列表成员。基类、数组、列表中的聚合体和指定成员初始化均可逐层保存底层数组。静态局部常量使用同一份编译期镜像，避免从指针与从成员重新取地址时指向两份数组。

圆括号聚合初始化、用户构造函数的形参及普通函数实参不会把这个资格传给临时列表。GCC 13 与 Clang 18 对 `constexpr auto x = Plan{1,{2,3}}` 等显式构造聚合体再初始化的写法、使用类内默认列表的 `Defaults{}` 存在分歧。advcc 接受这些直接构造形式，与 GCC 13 一致。跨工具链样例优先写 `constexpr Plan x{1,{2,3}}`。

返回指向临时数组的列表不会延长数组寿命。把这种返回值保存到 `constexpr` 或 `constinit` 变量会触发诊断。函数内缺少静态存储期的非空 `constexpr` 列表同样不能带走自动存储的地址，常量求值函数内部临时计算可用普通局部列表。

## 当前边界

数组模板形参支持常见的固定长度和直接命名的维度。复杂边界算式不会反推模板参数。列表形参支持直接写出标准类型、using 引入和单层透明类型别名。GCC 与 advcc 可通过单层别名模板推导列表元素，Clang 18 的对应写法无法完成推导。需要兼容这三者时，建议形参直接使用 std::initializer_list<T>。对复杂的用户定义转换、聚合候选及重载函数名组成的列表，建议显式指定元素类型。

对应回归位于 compiler/tests/corpus/aggregates、compiler/tests/corpus/initializer_list 和 compiler/tests/corpus/modern/il_*.cpp。compiler/tests/cli.py 另覆盖错误诊断及三个列表最值接口的空列表行为。
