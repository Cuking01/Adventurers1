# C++17 模板探测与替换失败

脚本可以用 `std::void_t` 判断某组类型或表达式能否成立，再用 `std::enable_if_t` 控制重载候选。下面的模板接收一个只读对象。如果它有公开、可调用的 `score()`，且返回类型为 `int`，就使用该值。其他类型走备用重载。

```cpp
#include <type_traits>
#include <utility>

template<class T, class = void>
struct Scorable : std::false_type {};

template<class T>
struct Scorable<T, std::void_t<decltype(std::declval<const T&>().score())>>
    : std::is_same<decltype(std::declval<const T&>().score()), int> {};

template<class T, std::enable_if_t<Scorable<T>::value, int> = 0>
int points(const T& x) { return x.score(); }

template<class T, std::enable_if_t<!Scorable<T>::value, int> = 0>
int points(const T&) { return 0; }

struct Skill { int score() const { return 7; } };
int main() { return points(Skill{}) + points(3); }
```

## 如何选择候选

1. 按形参推导模板实参并代入默认值、形参类型、返回类型或偏特化实参。函数尾置返回类型能看到参数名，例如 `auto read(const T& x) -> decltype(x.get())`。
2. 在需要立即判断的声明位置，`decltype` 复用常量求值器的不求值路径。成员不存在、不可访问、已删除、重载不匹配或引用限定符不符时，可排除相应候选。嵌套类型、属性常量、`sizeof`、下标和简单可调用对象也可用于探测。模板参数中的比较与移位建议像 `(sizeof(T) > 1)` 一样加圆括号。
3. 在剩余候选中执行正常重载选择。全部失败时报告无匹配候选。选中的函数体与代换时额外实例化的定义仍须合法。例如推导另一个函数的 `auto` 返回类型时，如果它的返回表达式包含错误，错误会继续报告。

## 探测成员地址

`std::void_t<decltype(&T::read)>` 要求这个名字存在且能在当前位置唯一取址。静态数据和静态函数得到普通指针，实例字段和实例方法得到成员指针。未给出目标签名时，有多个可见重载就会探测失败。若关心的是“能否以指定参数调用”，直接探测调用表达式，允许重载决议选择一个候选。

基类的访问权限和名字遮蔽在原始路径上检查。友元函数在类外定义时仍持有它的访问权限，其他函数不会因此获得权限。对象表达式取址 `&obj.read` 可以指向数据或静态函数，不能用来取得实例方法的成员指针。正例和反例见 compiler/tests/corpus/sfinae/address.cpp、address_methods.cpp、address_static.cpp、address_imports.cpp 和 compiler/tests/corpus/members/static_friend.cpp。

当派生类用 `using Base::read` 引入静态成员时，`Derived::read(x)` 与按目标函数指针类型选取 `&Derived::read` 都使用派生类可见的重载集合。访问级别取自引入声明，函数地址仍属于原定义。若只选到实例方法，调用必须提供对象。

`decltype(&T::template read<int>)` 会按显式模板实参解析。若实际类型只有一个普通函数，探测失败并继续考虑其他候选。回归用例在 compiler/tests/corpus/sfinae/static_imports.cpp 和 compiler/tests/corpus/sfinae/qualified_template.cpp。GCC 13 与 Clang 18 对私有继承后重新公开的静态方法模板取址判断不同，脚本遵循重新公开的访问级别，双宿主对照使用公开继承。

## 隐式转换

模板在不求值的调用表达式中先选择最佳重载，再检查用于初始化参数的转换。已删除的最佳匹配会让探测失败，其他较差的候选不会接替。数据指针、成员指针和记录引用的基类路径必须可访问且唯一。复制或移动记录时也会检查特殊成员和子对象，按值传入同类型纯右值时保留强制消除复制的语义。无捕获 Lambda 转换到函数指针时必须匹配参数列表和返回类型。

`std::is_convertible_v<From, To>` 用这些规则探测按值或引用传参。目的类型是数组或普通函数时返回 false，两个类型都是 void 时返回 true。结果限于当前方言支持的转换，例如不能借此检测尚未支持的任意用户定义类到类转换链。用例见 compiler/tests/corpus/type_traits/convertible.cpp、compiler/tests/corpus/type_traits/closure_pointers.cpp 和 compiler/tests/corpus/sfinae/implicit_arguments.cpp。

`int* p` 绑定到 `const int* const&` 后，引用仍指向原来的指针对象。改变 p 会影响随后通过引用读取的指针。嵌套指针和成员指针也保留这种同一性。绑定到 `const int*&` 则允许借引用写入本不该写回 p 的值，因此不合法。指针左值也不能绑定到 `const int*&&`。运行时和常量求值回归见 compiler/tests/corpus/overloads/reference_qualification.cpp、compiler/tests/corpus/overloads/reference_nested.cpp 和 compiler/tests/corpus/type_traits/qualified_bindings.cpp。

单独的引用绑定矩阵覆盖 25 种指针、数组、函数、成员指针及相应的引用类型。每对类型按两个方向检查赋值、构造和隐式转换。GCC 13 和 Clang 18 对 4 组指针右值的深层限定变化和 2 组通过引用构造数组的结果不同，剩余 1869 组可逐项比较。另对 936 组重载比较唯一胜出的候选或无法调用的结果。除去两编译器在右值引用和多层限定变换上的 19 处分歧，保留 917 组。执行结果见 compiler/tests/corpus/overloads/pointer_qualification.cpp。

```sh
python3 compiler/tests/trait_differential.py --bindings-only --advcc build/advcc/advcc --cxx g++ --cxx clang++-18 --check-headers
```

## 使用边界

- `std::declval<T>()` 可通过 `<utility>` 引入，脚本库也在 `<type_traits>` 中提供。它的声明类型为 `std::add_rvalue_reference_t<T>`，保留引用折叠和 `void` 特例。它可用于 `decltype` 等不求值操作数，不构造对象，也不执行被探测的方法。实际调用会触发编译错误。
- `<type_traits>` 提供 `std::void_t` 和 `std::enable_if_t`。类型探测可以组合为 `std::void_t<typename T::key_type, decltype(std::declval<T&>().reset())>`。同一模板的类型形参默认值不构成新的签名。需要两个互斥重载时，推荐例子中的非类型形参写法。
- 这里只支持脚本语言内常见的声明与表达式代换。完整的两阶段名字查找、任意构造表达式与类型转换探测、任意嵌套访问路径和 C 风格省略号函数仍有限制。语法错误、实例化深度和求值预算超限均会直接报错。函数声明顺序与参数依赖查找见 docs/advcc-namespaces.md，概念和约束见 docs/advcc-constraints.md。

正例位于 compiler/tests/corpus/sfinae/。选中函数体、被实例化的其他定义和无法直接执行的 `std::declval` 的诊断回归位于 compiler/tests/diagnostics_test.cpp 与 compiler/tests/cli.py。

## 指针和零字面量

表达式探测只知道类型时，不能用临时存放的零值判断空指针常量。编译器单独记录整数零字面量。指针可以与 `nullptr` 或字面量 `0` 比较，普通整数表达式即使恰好为零也不能自动当作空指针。比较成员指针、回调、对象指针、条件表达式和函数实参都使用这个区分。指针加减还要求有完整的元素类型，偏移为零时同样检查。

compiler/tests/trait_differential.py 用 20 种操作数两两组合，检查相等、不等、顺序、条件、加法和减法六组表达式能否通过替换。只比较是否可形成表达式，避免实际对无关对象做减法或依赖未指定的地址顺序。compiler/tests/corpus/sfinae/pointer_operands.cpp 和 compiler/tests/corpus/sfinae/pointer_calls.cpp 另测可执行路径。
