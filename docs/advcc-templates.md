# advcc 模板与参数包

## 展开与折叠

```cpp
template<class F, class... T>
int best(F score, const T&... entries) {
    int result = 0;
    auto consider = [&](int n) { if (n > result) result = n; };
    (consider(score(entries)), ...);
    return result;
}

int main() {
    return best([](int x) { return x * 2; }, 3, 9, 4);
}
```

参数包可包含零个元素。类型、整型和 auto 非类型模板形参支持尾部参数包。函数形参可用值、指针和引用形式，包括 `Ts&&... args` 加 `std::forward<Ts>(args)...`。也可用 C++20 的 `auto&... args`。支持从函数尾部形参、类模板实参列表推导包，以及类模板偏特化中的尾部展开。函数参数列表、调用实参、列表初始化和模板实参可以展开。用 `sizeof...(T)` 或 `sizeof...(entries)` 读取数量。

折叠表达式支持一元和带初值的二元左右折叠。比如 `(... - x)` 对三个元素求 `(x0 - x1) - x2`，`(x - ...)` 则求 `x0 - (x1 - x2)`。内建逻辑运算保留短路，逗号从左到右求值。空包的一元折叠只支持逻辑与、逻辑或和逗号，依次得到 true、false 和 void。算术折叠若允许空包，请写成 `(0 + ... + x)` 一类带初值的形式。

## 实现与边界

模板定义保留词法作用域和令牌，选定类型或数值后重新解析并缓存实例。每个包元素对应一个内部类型别名、常量或形参名，包括引用折叠后的完整类型。展开时优先处理内层展开所属的名字。折叠按指定结合顺序生成普通二元表达式树，沿用已有短路、重载及常量求值逻辑。相关实现位于 compiler/src/cpp/templates.cpp、compiler/src/cpp/deduction.cpp 和 compiler/src/cpp/packs.cpp。

每组模板形参和函数形参只支持一个末尾参数包。同一模式里同时展开的包必须等长。尚未覆盖基类列表、初始化捕获、using 声明的展开、模板模板形参、完整的重载偏序和 SFINAE。多个可行的类偏特化可能报告歧义。C 式省略号函数不受支持。

每个包最多 256 个元素，单个翻译单元最多生成 100 万个展开令牌、4096 个模板实例，模板实例化深度上限为 64。普通解析、常量求值以及最终 VM 程序仍有各自的限制。回归样例位于 compiler/tests/corpus/packs 和 compiler/tests/corpus/modern/auto_pack.cpp。

## 运算符模板

成员函数模板可以定义下标、调用、赋值、算术等重载。自由运算符模板和普通函数模板都能按参数的关联命名空间查找。常量求值和运行时选择共用实例化缓存，实参转换同样好时优先普通函数。若左操作数已声明同名成员运算符，当前先尝试该成员集合，尚未统一排列成员与自由候选。验证见 compiler/tests/corpus/operator_templates。

## 依赖前序类型的数值参数

支持 `template<class T, T N>` 和 `template<class T, T... Values>`。T 需解析为允许的整型或枚举。显式实参和推导结果均按 T 转换，再查找已缓存的特化。通过直接以类模板实例为右侧的别名，可以推导重排过的形参和末尾参数包。

utility 中的 std::integer_sequence 和 std::index_sequence 使用这些规则。make_integer_sequence、make_index_sequence 递归生成前半段，再复制并平移得到后半段，奇数长度再补最后一个下标。这样 256 项也能在模板深度限制内生成。index_sequence_for 以给定类型数为长度。
