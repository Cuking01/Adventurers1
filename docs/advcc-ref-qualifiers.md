# advcc 成员函数引用限定符

从 C++11 起，非静态成员函数可以用 `&` 或 `&&` 限定接收对象。限定符写在形参列表和可选的 `const` 之后，位于 `noexcept`、尾置返回类型和 `override` 之前。类外定义要和声明完全一致。

```cpp
#include <utility>

struct Score {
    int points;
    int& value() & { return points; }
    const int& value() const & { return points; }
    int value() && { return points; }
    int value() const && { return points; }
};

int main() {
    Score score{7};
    score.value() += 2;
    int saved = std::move(score).value();
    return saved + Score{3}.value();
}
```

这里左值访问器返回引用，临时对象的访问器按值返回，避免调用者持有已经销毁的成员。如果访问器返回右值引用，调用者仍要保证原对象的寿命。

## 如何选择重载

下表假定其他参数匹配程度相同。每行从左到右列出接收对象可以调用的限定版本。

| 接收对象 | 优先顺序 |
| --- | --- |
| 可修改左值 | `&`、`const &` |
| 只读左值 | `const &` |
| 可修改右值 | `&&`、`const &&`、`const &` |
| 只读右值 | `const &&`、`const &` |

`const &` 也能接收临时对象。如果想禁止临时对象调用只读访问器，可以把 `const &&` 版本声明为 `= delete`。若一个候选的接收对象匹配更好，另一个候选的普通参数匹配更好，调用可能有歧义。

没有引用限定符的成员函数依然可以在左值和右值上调用，保留原来的 `const` 限制。同一个类内，参数列表相同的同名普通成员不能混用有限定与无限定的声明。构造函数、析构函数、静态成员和自由函数都不能带引用限定符。

即使正在执行 `&&` 成员函数，`*this`、`this->member` 和有名字的右值引用形参依旧是左值。把当前对象交给另一个右值重载时，需要显式写 `std::move(*this)` 或相应的引用转换。范围循环的隐式范围变量同样是左值。

## 实现边界

普通调用和常量求值共享接收对象的可行性和排序逻辑。成员模板、转换函数、运算符、继承的成员和 `using` 引入的重载都参与检查。虚函数的各个引用限定版本有独立槽位，调用前按静态类型选择重载，执行时再按对应槽位分派。限定符保存在前端声明中，VM 仍接收一个隐式对象地址。

本阶段没有加入 `volatile` 成员、显式对象形参或成员函数指针。常量求值仍受原有特殊成员函数支持范围约束，类对象之间的非平凡赋值和右值限定的拷贝、移动赋值会给出诊断。模板的混用检查覆盖可以在实例化前识别的参数形状，复杂依赖类型的等价判定尚不完整。

正例见 compiler/tests/corpus/member_qualifiers/，编译失败的回归用例见 compiler/tests/diagnostics_test.cpp。
