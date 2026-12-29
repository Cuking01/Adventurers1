# 显式对象形参

C++23 的显式对象形参把接收调用的对象放在第一个形参位置。一个函数模板可以同时保留可写、只读和临时对象的引用类别。

```cpp
struct Box {
    int value;
    template<class Self>
    constexpr decltype(auto) get(this Self&& self) {
        return (static_cast<Self&&>(self).value);
    }
};
```

调用写作 box.get()。函数体用形参名访问实例，没有隐式 this。接收者参与普通形参推导和重载选择。值形参在进入函数前复制对象，引用形参直接绑定。对显式对象成员取地址得到普通函数指针，例如 int read(this const Box&) 的地址类型为 int (*)(const Box&)。

泛型 Lambda 也可以给闭包对象命名，支持递归。若返回类型依赖递归调用，需写出返回类型。

```cpp
constexpr auto fact = [](this auto&& self, int n) -> int {
    return n < 2 ? 1 : n * self(n - 1);
};
static_assert(fact(4) == 24);
```

## 实现边界

- 采用普通函数调用约定，接收者是首个实参。保留类成员的可见性检查。有捕获的 Lambda 在内部仍保留原有闭包地址，按显式形参的限定访问捕获。
- 显式对象必须是首形参，不能有默认实参。不允许 static、virtual、成员函数的尾置 const 或引用限定。显式对象 Lambda 不接受 mutable 或 static。
- 当前面向同一类里的普通成员、操作符和泛型 Lambda。暂不支持显式对象的赋值及转换运算符、同名函数同时采用隐式与显式对象、复杂 using 引入的重载集合或依赖基类推导最派生接收者。
- 不提供显式对象 Lambda 到普通函数指针的隐式转换。可以用命名类的显式对象成员函数取地址。

## 验证

compiler/tests/corpus/cpp23/explicit_*.cpp 包括读写、引用折叠、左值与右值、普通函数指针、下标、函数调用、相等运算、变参模板和递归 Lambda。外部改编的来源见 compiler/tests/corpus/clang_sema/README.md。

这批语法使用 Clang 18 的 C++23 模式做宿主对照，GCC 13 尚不能解析显式对象形参。Clang 18 在本机对一个带引用捕获的递归 Lambda 生成宿主目标码时发生内部错误，入库的捕获用例采用按值捕获，并在常量求值及运行时检查结果。
