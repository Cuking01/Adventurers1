# 普通类型转换函数的类外定义

类内声明的转换函数可以在外围命名空间中定义。转换目标在所属类的作用域中查找，因此实现可以使用类内的私有类型别名。定义沿用声明的访问权限和 explicit 条件，须匹配返回类型、const、引用限定符及 constexpr。

```cpp
class Score {
    using Count = int;
    int points;
public:
    constexpr Score(int n) : points(n) {}
    constexpr operator Count() const;
};
constexpr Score::operator Count() const { return points + 1; }
static_assert(int(Score{4}) == 5);
```

支持前导 `::`、命名空间路径、嵌套类和已完整显式特化的类模板。完整特化类自身的普通成员按普通类写法定义，构造和析构也可用同样的限定名。编译器不把命名空间中的普通带括号声明误判为构造函数。

这一入口只处理没有模板头的普通成员定义。主模板或偏特化的成员若依赖外围模板参数，请先在类内给出实现。继承的类型别名建议写全基类限定名。测试见 compiler/tests/corpus/conversion_definitions。

## 转换函数取址

对普通转换函数可以写 `auto read = &Score::operator int;`。同一目标类型有多个重载时，写出完整成员函数指针类型，例如 `int (Score::*read)() const = &Score::operator int;`。指针调用 `(score.*read)()` 保留引用返回、基类子对象调整和虚派发，直接调用 explicit 转换也不要求该转换可隐式进行。

访问级别、删除标记、const、引用限定符和返回类型按普通成员函数指针规则检查。测试见 compiler/tests/corpus/conversion_addresses。
