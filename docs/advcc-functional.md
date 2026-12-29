# 脚本中的可调用对象和引用

`<functional>` 支持把函数、Lambda 和带 `operator()` 的对象交给算法。算法常会复制传入的对象。需要在调用后查看同一份状态时，可以传 `std::ref`。

```cpp
#include <algorithm>
#include <functional>

struct Ready {
    int cost;
    int checks;

    bool operator()(int mana) {
        ++checks;
        return mana >= cost;
    }
};

int main() {
    int mana[] = {3, 4, 9, 2};
    Ready ready{4, 0};
    auto blocked = std::not_fn(std::ref(ready));
    int count = int(std::count_if(mana, mana + 4, blocked));
    return 10 * ready.checks + count;
}
```

上例中共检查四次，两个元素不满足条件，返回 42。

## 引用和生命周期

- `std::reference_wrapper<T>` 保存指向现有对象的指针，`get()` 和到 `T&` 的隐式转换访问原对象。给包装器赋另一个左值会改变指向。要修改当前目标，使用 `wrapper.get() = value`。
- `std::ref(x)` 保留 x 的可写性，`std::cref(x)` 只提供只读访问。`const auto r = std::ref(x)` 限制 r 自身重新绑定，仍可以修改可写的 x。重复调用 `ref` 和 `cref` 会沿用包装器里的引用。
- 包装器不延长目标的生命周期。直接包装临时对象或把它赋给包装器会在编译期报错。使用者仍要保证原对象存活，例如不能在函数返回后继续引用其局部变量。
- `std::make_pair` 和 `std::make_tuple` 把引用包装器展开成引用元素，普通实参按值保存。用 `std::pair p{std::ref(x), 1}` 直接推导类型，会保留包装器对象。
- `<memory>` 提供 `std::addressof(x)`，可以取得真实指针并保留 const 限定。它绕开类型自定义的 `operator&`。脚本使用内建的 `__adv_addressof`，宿主脚本头验证使用 GCC 或 Clang 内建操作。

## 调用和运算

`std::invoke(f, args...)` 转发参数并保留返回引用。`std::invoke_r<R>(f, args...)` 让返回值按 R 进行隐式转换。传入 void 时，仍然完整执行调用，再丢弃返回值。指定引用返回类型前要确认引用指向的对象在使用期间仍然存活。

脚本库对 `invoke_r<R>` 和 `visit<R>` 的引用结果做保守检查。允许直接绑定已有引用、添加 const、转为可访问的基类引用，以及从 `std::reference_wrapper` 取得兼容引用。把按值返回的 int 转成 `const int&`，或把 `int&` 转成 `const double&`，都会产生临时对象，编译器会拒绝。自定义包装器若依赖隐式引用转换，请在访问器里显式返回指向存活对象的引用。这个检查不能发现函数内部已经返回失效引用的情况。

`std::identity{}(x)` 原样转发 x，保留值类别和数组类型，适合给投影参数提供默认实现。`std::not_fn(f)` 保存 f 的值并对调用结果取反。若 f 来自 `std::ref`，它保存引用包装器。

下列运算对象都支持指定类型或使用透明特化。例如 `std::plus<int>{}(2, 3.5)` 先把参数转换为 int，得到 5。`std::plus<>{}(2, 3.5)` 使用原始类型计算，得到 5.5。

| 类别 | `std` 中提供的模板 |
| --- | --- |
| 算术 | `plus`、`minus`、`multiplies`、`divides`、`modulus`、`negate` |
| 比较 | `equal_to`、`not_equal_to`、`less`、`less_equal`、`greater`、`greater_equal` |
| 逻辑 | `logical_and`、`logical_or`、`logical_not` |
| 位运算 | `bit_and`、`bit_or`、`bit_xor`、`bit_not` |

逻辑仿函数的实参在进入调用前已经求值。有短路需求时直接写 `&&` 或 `||`。比较不同对象地址时，排序结果不适合作为跨平台的决策依据。

## 预先绑定参数

`std::bind_front(f, a, b)` 返回一个可调用对象。再传入 x 时，它调用 `f(a, b, x)`。`std::bind_back(f, a, b)` 则调用 `f(x, a, b)`。前者对应 C++20，后者和 `invoke_r` 对应 C++23。

```cpp
#include <functional>

struct Resource {
    int mp;
    bool enough(int cost) const { return mp >= cost; }
};

int main() {
    Resource current{8};
    auto ready = std::bind_front(&Resource::enough, std::cref(current));
    auto can_cast = std::bind_back(&Resource::enough, 7);
    int first = ready(5);
    current.mp = 6;
    return 100 * first + 10 * ready(7) + can_cast(current);
}
```

上例返回 100。绑定时按 `decay_t` 保存可调用对象和各实参，普通对象按值复制或移动，数组和函数转为指针。`std::cref(current)` 让后续调用看到同一对象的新状态。原对象销毁后，不得继续使用持有其引用或指针的绑定器。

绑定器和 `not_fn` 按调用时的 const 属性和左右值类别转发内部对象。绑定了仅可移动的值并希望按值传入函数时，可以调用 `std::move(bound)(args...)`。新传入的参数独立转发。绑定器保留 `reference_wrapper` 本身，普通按引用接参的函数会通过隐式转换取得被引用的对象。

## 用数据成员选择字段

```cpp
#include <functional>

struct State { int hp, mp; };
template<auto Field> int read(const State& s) { return s.*Field; }

int main() {
    State s{70, 24};
    int State::*field = &State::mp;
    std::invoke(field, std::ref(s)) -= 6;
    auto hp = std::mem_fn(&State::hp);
    return hp(&s) + read<&State::mp>(s);
}
```

返回 88。字段本身可以是数组、记录或指针。直接用 `object.*field`、`pointer->*field`，或通过 `std::invoke`、`std::mem_fn`、`std::apply` 访问。调用辅助函数接受对象、原生指针、引用包装器，以及解引用后能取得对象的自定义类型。`<type_traits>` 可用 `is_member_pointer`、`is_member_object_pointer`、`is_member_function_pointer` 和 `is_function` 及对应的 `_v`。

- 取址时检查访问权。普通字段通过 `&C::name` 取得，引用成员不允许取成员指针。继承的字段以声明它的类为准。基类成员指针可转换到具有可访问且无歧义基类的派生类，逆向需显式转换。只能把转换结果应用到实际具有该成员的对象。
- 成员指针支持零初始化、判空、相等比较、条件表达式和常量求值。取字段前需要排除空值。常量求值会诊断解引用空值，运行期和普通指针一样由脚本保证有效性。
- 数据成员指针在 VM 占一个单元。0 表示空，其他值表示字段的单元偏移加 2 的 32 次方。逆向转换可能生成负偏移，偏移 -1 也必须能与空值区分。类内依赖字段地址的静态常量等布局完成后再求值。
- 模块接口同时检查所属记录布局和字段类型。偏移不需要全局地址重定位。跨模块的记录仍受模块接口限制。

对应回归在 compiler/tests/corpus/member_pointers 和 compiler/tests/object_test.cpp。

## 编译期回调表

普通函数和静态成员函数可直接存入 constexpr 变量、记录和数组。已知目标类型时，编译器用完整签名选择重载。传入非类型模板形参可使用 `template<auto F>` 或先用 `using` 声明函数指针类型。

```cpp
using Score = int (*)(int);
constexpr int low(int hp) { return -hp; }
constexpr int high(int hp) { return hp; }
constexpr Score table[] = {low, &high};
template<auto F>
constexpr int rank(int hp) { return F(hp); }
static_assert(table[0](5) == -5);
static_assert(rank<&high>(7) == 7);
```

编译期可以取得运行期函数的地址，实际调用的路径必须有可用的 constexpr 定义。空指针、实参数量错误及不兼容的目标签名均有诊断。全局或跨模块使用回调表时按类型重定位。表中只有地址被导出、函数体在本模块没有直接调用者的情况也会触发模板实例化。普通数据指针仍遵守常量求值中的存储期限制。

## 用成员函数指针选择操作

```cpp
#include <functional>

struct Score {
    int base;
    int add(int amount) const { return base + amount; }
    int subtract(int amount) const { return base - amount; }
};

int main() {
    using Rule = int (Score::*)(int) const;
    Rule rule = &Score::subtract;
    Score state{10};
    return (state.*rule)(4) + std::invoke(&Score::add, &state, 2);
}
```

返回 18。取址使用 `&类名::方法`。重载可以通过目标类型或 `static_cast` 选择，限定符包含 `const`、`&` 和 `&&`。直接写 `(object.*rule)(args...)`、`(pointer->*rule)(args...)`，或者交给 `std::invoke`、`std::mem_fn` 和 `std::apply`。成员函数默认实参不随指针传递。

成员函数指针的低 32 位为从 1 开始的 VM 函数编号，高 32 位为有符号的接收对象偏移，空指针仍为全零。虚函数取址会按需产生一个共享的转发函数。转发函数从接收对象的虚表读取实际被调函数和第二次 this 调整量，沿用普通虚调用的参数、返回值和析构约定。引用或按值对象参数只传递原有存储，不在转发函数中复制或析构。

成员函数指针可存入 constexpr 变量、数组和记录，可用作模板非类型实参。常量求值可通过指针调用符合要求的非虚成员函数，保留 const、引用限定和基类调整。可以取虚函数地址并存入常量，调用则在运行期派发。

```cpp
struct Unit {
    int hp;
    constexpr int after(int loss) const { return hp - loss; }
};
template<auto Op>
constexpr int estimate(const Unit& u) { return (u.*Op)(10); }
static_assert(estimate<&Unit::after>(Unit{55}) == 45);
```

编译期按声明身份区分各个方法。生成代码或静态数据时，再把声明映射到本模块的函数编号。链接器只重定位声明类型为函数指针或成员函数指针的单元，普通整数和空指针不受影响。脚本禁止使用 `noexcept`。静态成员函数沿用普通函数指针。

回归见 compiler/tests/corpus/method_pointers 与 compiler/tests/object_test.cpp。

## 范围与验证

这组接口通过模板展开，包装器本身无需动态分配。需要运行时更换回调目标时可用 function_ref、function 或 move_only_function，见 docs/advcc-callables.md。尚未提供 std::bind。未实现完整的约束及条件异常规范。

`compiler/tests/corpus/functional` 包含 C++17 正例和由 `compiler/tests/cli.py` 启用的负例，覆盖临时对象、只读写入、重载取址和引用重绑。C++20 与 C++23 的绑定用例位于 compiler/tests/corpus/modern 和 compiler/tests/corpus/cpp23。原生库未提供 `bind_back` 时，对照程序以显式 Lambda 保存同样的值和引用，脚本头仍直接测试该接口。

```sh
python3 compiler/tests/differential.py --advcc build/advcc/advcc --suite functional --suite type_traits --suite modern --suite cpp23 --suite tuple --suite member_pointers --suite method_pointers --cxx g++ --cxx clang++ --check-headers --ubsan
python3 compiler/tests/cli.py --advcc build/advcc/advcc
```

## 检查调用表达式

`<type_traits>` 提供 `std::invoke_result_t<F, Args...>`、`std::is_invocable_v<F, Args...>` 和 `std::is_invocable_r_v<R, F, Args...>` 及对应类模板。调用不存在时，invoke_result 不提供 type，两个判断返回 false。参数按给定的类型和值类别参与重载选择。传入 `F&` 可以检测一个有状态的左值回调。

```cpp
#include <functional>

struct Planner {
    int score;
    int read() const { return score; }
};
static_assert(std::is_invocable_r_v<int, decltype(&Planner::read), const Planner&>);
static_assert(std::is_same_v<std::invoke_result_t<decltype(&Planner::score), Planner&>, int&>);
static_assert(!std::is_invocable_v<decltype(&Planner::read), int>);
```

成员调用检查基类是否可访问、是否存在多条路径、成员的 const 和引用限定。普通函数引用、成员指针、仿函数、Lambda、引用包装器及自定义解引用操作按同一规则检查。返回值转换保留纯右值的强制复制消除。推导其他函数的 auto 返回类型时，其函数体内的错误仍会报告。尚未提供异常相关的 nothrow 特征，也不检查 C++23 新增的临时量引用悬空约束。用例见 compiler/tests/corpus/type_traits/invocable*.cpp。
