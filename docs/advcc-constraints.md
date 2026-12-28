# advcc 的模板约束

## requires 表达式

区间迭代、选择评分器和访问可选的对象成员都需要检测表达式是否合法。原有类型替换和未求值检查可以复用，因而先在这些场景引入 C++20 的 requires 表达式。闭包、重载和库代码仍走同一前端和 VM 后端。

```cpp
template<class T> constexpr bool readable = requires(const T& x) {
    typename T::Key;
    x.score();
    { x.score() + 1 };
    requires (T::enabled > 0);
};

template<class T> constexpr int score(const T& x) {
    if constexpr (readable<T>) return x.score();
    else return 0;
}
```

- 括号内的局部形参只有类型和名字，没有存储、构造或析构。它们可以出现在类型检查中，不能提供运行时的值。形参不允许默认实参。
- 简单要求检测表达式是否成立，类型要求检查具名类型，带花括号的复合要求按表达式的实际值类别检查。嵌套要求的结果须为布尔常量。
- 要求逐条检查。遇到第一个替换失败或不满足的嵌套要求就停止，后续要求不会再触发模板实例化。没有执行被检测的操作，也不生成相应的 VM 指令。
- 在模板内，直接由类型替换引起的失败可以使表达式得到 false。语法错误、模板展开限制、实例化其他定义时的错误仍会报告。非模板作用域中的非法操作也会报错。
- 检查复用 decltype、构造和赋值特征的实现。列表窄化覆盖标量、普通字段、数组元素和普通构造形参，花括号省略、指定初始化与嵌套列表的完整诊断仍有边界。尚未提供 noexcept 要求和全部标准约束规则。

## 验证

compiler/tests/corpus/constraints 覆盖名字查找、访问控制、无副作用查询、短路、构造、赋值和嵌套要求。compiler/tests/trait_differential.py 还将 65 种操作和 30 种类型组合。GCC 13 和 Clang 18 对数组类型的单实参函数式转换有分歧，双宿主对照排除这一组。

```sh
python3 compiler/tests/trait_differential.py --advcc build/advcc/advcc --cxx g++ --cxx clang++ --check-headers
python3 compiler/tests/differential.py --advcc build/advcc/advcc --suite constraints --cxx g++ --cxx clang++ --check-headers --ubsan
```
