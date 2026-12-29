# advcc 的命名空间与参数依赖查找

脚本可把同一命名空间拆到多个头文件和定义块里。每个翻译单元按限定名保存声明，重新打开时保留已有的命名空间别名、`using` 和内联关系。支持 C++17 的 `namespace sim::board`、`inline namespace v1`，也接受 C++20 的 `namespace sim::inline v1::board`。同一父作用域下重复的匿名命名空间共享声明。

```cpp
namespace battle {
inline namespace v1 {
struct Actor { int hp; };
constexpr int score(Actor t) { return t.hp; }
}
}
namespace tactics {
template<class T> constexpr int score(T) { return 1; }
template<class T> constexpr int run(T t) {
    return score(t) * 10 + (score)(t);
}
}
static_assert(tactics::run(battle::Actor{8}) == 81);
int main() { return tactics::run(battle::v1::Actor{4}); }
```

这里 `score(t)` 同时匹配当前命名空间的模板和实参所属命名空间提供的普通函数，重载决议优先选中后者。`(score)(t)` 对函数名加了括号，只走普通查找。限定调用 `tactics::score(t)` 也只走普通查找。

## 名称和重载

- `using a::f, b::f` 引入声明时可见的重载，在后续定义块仍然有效。之后新加的同名重载不会自动进入这组候选。已引入函数的前置声明可以在后面补定义。
- `using namespace a` 查找时会访问目标空间，允许看见在指令之后、使用之前加入的声明。更内层的同名声明可以遮蔽外层声明。循环或多条路径引入同一声明不会重复产生候选。
- `outer::f` 会一并检查 `outer` 的内联子命名空间。同名函数参与重载，同名且不同的对象或类型会产生歧义诊断。`::name` 从全局作用域开始。
- 有目标类型的取址按该签名筛选普通函数和模板，不基于参数类型追加查找。`f<>` 即使模板实参为空也只选择模板。

## 参数依赖查找（ADL）

未限定的函数调用可根据实参关联的类、基类、外层类、枚举、模板类型实参和函数参数等找到候选。内联命名空间与其父级、同一父级的其他内联空间互相关联。查找会看见这些空间中的 `using a::f`，同时忽略 `using namespace a`。C++20 的 `f<3>(obj)` 可在只有 ADL 可见模板时使用。

只有类内友元声明的普通函数可通过该类参与的 ADL 找到。同一命名空间中无关的类不会引入这个友元。直接写 `ns::f(x)` 需要另有命名空间作用域的声明。

运算符表达式也会查找当前命名空间及 `using` 引入的非成员函数。比如为 `game::Hero` 提供了 `policy::operator+`，在块内写 `using policy::operator+` 后，`hero + 1` 会把它和 `game` 中的候选一起比较。比较表达式需要重写时，按 `operator==` 或 `operator<=>` 各自的可见声明查找。回归用例位于 compiler/tests/corpus/namespaces/operator_imports.cpp 和 compiler/tests/corpus/modern/operator_lookup.cpp。

## 声明顺序

调用点和函数取址处只考虑当时可见的普通函数和函数模板。后文可以补齐已经声明的函数体。若先声明 `int score(double)`，在调用 `score(1)` 后才声明 `int score(int)`，前一次调用仍然选择前者。具名回调传给函数模板时也按取用处的重载集合推导。

在模板中，普通函数查找以模板定义为准。若调用依赖模板实参，实例化时可经 ADL 补充候选。比如先定义 `run(T x)` 调用 `score(x)`，再定义 `game::score(game::Hero)`，后者可以参与 `run(game::Hero{})`。后写的全局 `score(int)` 不能通过这种方式加入 `run(1)`。返回类型代换、约束检查、常量求值和运行时代码使用同一组可见候选。

类内成员函数体可以使用同一类后面声明的成员。若基类依赖模板参数，调用该基类的成员可写 `this->f()` 或先写 `using Base<T>::f`。

前端仍在实例化时解析模板体，按形参、局部变量的类型来源和实参中的名字判断依赖性。复杂的别名链、间接推导出的依赖类型、友元模板、跨翻译单元的可见性和完整的实例化点规则尚未覆盖。建议在定义模板前声明要参与普通查找的函数。

正例位于 compiler/tests/corpus/namespaces 和 compiler/tests/corpus/modern/ns_*.cpp，歧义与错误用法的回归位于 compiler/tests/diagnostics_test.cpp。
