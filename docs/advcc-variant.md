# 脚本库的 std::variant

`#include <variant>` 提供运行时的互斥候选值。策略可以直接返回不同形状的决定。例如把等待、使用技能和本轮无建议放在同一个类型里。

```cpp
#include <variant>

struct Wait { int ticks; };
struct Use { int ability; int target; };
using Plan = std::variant<std::monostate, Wait, Use>;

int choose(int slot) {
    Plan plan;
    if (slot < 0) plan = Wait{2};
    else if (slot < 5) plan = Use{3, slot};
    if (const auto* use = std::get_if<Use>(&plan)) return use->target;
    return -1;
}
```

## 候选与构造

- 模板接受非空类型列表，主要面向 2～4 种候选。支持数值、指针、普通记录及能按需构造、赋值、销毁的类。引用、数组、void 和顶层 const 类型不可用。需要引用时可传指针或 `std::reference_wrapper`。
- 默认构造对第 0 个类型做值初始化。可以把 `std::monostate` 放在开头表示空状态。它是一个真实候选，索引为 0，也需要访问器处理。
- 直接传值构造或赋值时，`std::decay_t<U>` 必须精确匹配一个候选。脚本不实现标准库完整的转换排序。需要数值转换时显式转换，或用 `std::in_place_type<T>`、`std::in_place_index<I>` 传构造实参。类型是否重复按脚本类型判定，例如脚本中的 `long long` 和 `int` 为同一类型。
- `emplace<T>(args...)` 和 `emplace<I>(args...)` 先销毁旧值，再原地构造并返回新值的引用。实参应当在旧对象销毁后依然有效。赋值到相同索引时调用该候选的赋值操作。复制或移动整个 variant 时按活跃索引分派，移动不重置来源的索引。
- 按类型或索引原位构造时可以直接传入非空同类型列表，例如 `action.emplace<Area>({1, 2, 4}, 3)`。列表元素支持不可复制对象。构造函数需要在调用期间读取列表，不能把临时列表中的指针留到后续帧使用。空列表写成有类型的 `std::initializer_list<int>{}`。见 compiler/tests/corpus/variant/areas.cpp 和 compiler/tests/corpus/variant/list_lifetime.cpp。
- 只构造和销毁当前活跃的对象。候选无需全部可默认构造。使用复制或移动操作时，所有候选都应具备对应的操作。访问器、析构和原地构造依赖候选的实际代码，前端无法提前模拟完整的标准类型特征。

## 读取与访问

| 接口 | 语义 |
| --- | --- |
| `index()`、`std::holds_alternative<T>(v)` | 读取当前索引或检查活跃类型 |
| `std::get<I>(v)`、`std::get<T>(v)` | 返回引用，保留 const 和左右值类别。活跃索引不符会触发 VM 故障码 7 |
| `std::get_if<I>(&v)`、`std::get_if<T>(&v)` | 返回指针。若传入空指针或索引不符，返回空指针 |
| `std::visit(visitor, values...)` | 按实参顺序转发各活跃候选，调用一次 `std::invoke`。所有组合的返回类型和值类别必须一致，可为 void 或引用 |
| `std::visit<R>(visitor, values...)` | C++20 写法。各组合的结果须能隐式转换为 R，指定 void 时执行调用并丢弃结果 |
| `std::variant_size_v<V>`、`std::variant_alternative_t<I, V>` | 编译期的候选数量及指定索引类型，也可使用对应的类模板 |

重复类型按索引区分。按类型访问要求该类型恰好出现一次。替换或销毁候选后，之前取得的指针和引用不再可用。脚本没有异常恢复，正常构造后 `valueless_by_exception()` 返回假。错误不会转换为可捕获的 `bad_variant_access`。

## 按状态和事件共同分派

例如把战斗状态和本次事件分别放在两个 variant 中。不需要先读取索引再转换类型。

```cpp
#include <variant>

struct Ready {};
struct Casting { int left; };
struct Start { int duration; };
struct Tick {};

using State = std::variant<Ready, Casting>;
using Event = std::variant<Start, Tick>;

struct Update {
    State operator()(Ready, Start s) const { return Casting{s.duration}; }
    State operator()(Casting c, Tick) const {
        if (--c.left <= 0) return Ready{};
        return c;
    }
    template<class S, class E>
    State operator()(S current, E) const { return current; }
};

int main() {
    State state;
    Event start = Start{3}, tick = Tick{};
    state = std::visit(Update{}, state, start);
    state = std::visit(Update{}, state, tick);
    return std::get<Casting>(state).left;
}
```

即使一次运行只走一条分支，编译时也要覆盖每种可能的组合。这里的通用重载表示忙碌时忽略开始事件，空闲时忽略计时事件。返回新的状态后再赋给原变量，访问器运行期间引用的旧状态始终有效。更完整的例子见 compiler/tests/corpus/variant/transitions.cpp。

可以传入多个 variant、单个 variant，或者让 `std::visit(f)` 调用无参函数。访问器和各候选分别保留 const 属性与左右值类别。转发过程不会复制或移动候选，访问器自身按值接收参数时仍会按相应的构造规则传值。支持普通函数、重载函数对象、Lambda 和成员指针。以成员函数指针为访问器时，首个 variant 提供对象、指针或引用包装器，后续 variant 提供成员函数的参数。

具名行动类型可以公开继承一个 variant，例如在另一个基类中携带行动发起者。访问前会确定唯一的 variant 基类，保留原实参的 const 与左右值类别。派生类另有同名 `index()` 时仍使用基类的活跃索引。要求该基类可访问、没有歧义，且派生对象内只有一个对应的基类子对象。`std::get`、`std::get_if` 与 `std::holds_alternative` 同样适用。编译期 `std::variant_size` 和 `std::variant_alternative` 仍要传入 variant 类型。例子见 compiler/tests/corpus/variant/derived.cpp。

需要不同返回类型时，例如同时返回 int 和 double，可以指定 `std::visit<double>`。显式要求引用时，脚本库沿用 `std::invoke_r` 的引用绑定检查，详见 docs/advcc-functional.md。通过临时 variant 取得的引用不能在完整表达式结束后继续使用。

## 比较和交换

同一 variant 类型可以使用 C++17 的六个比较运算符。索引不同时按索引比较，重复类型也遵守这一规则。索引相同时才对活跃值使用对应的运算符。每一种候选都要支持此次使用的运算，例如只用 `<` 排序只需提供 `<`。`std::monostate` 的任意两个值相等。浮点候选保留 NaN 的无序比较行为，排序时应避免引入 NaN。以索引区分行动优先级的例子见 compiler/tests/corpus/variant/scheduling.cpp。

`a.swap(b)` 和 `std::swap(a, b)` 要求每个候选都可以移动构造和交换。相同索引直接交换两个活跃值，支持通过参数关联查找使用候选自己定义的 swap。不同索引通过移动构造交换内容，会结束原来两个对象的生命周期，之前取得的引用和指针随之失效。移动构造可用但移动赋值已禁用的例子见 compiler/tests/corpus/variant/swap_custom.cpp。

暂不提供三路比较、哈希和常量表达式中的 variant 构造与访问。

## 存储与计费

对象本身使用一个索引单元和所有候选中最大的 `sizeof(T)` 个单元。无需堆分配，候选自身的内存申请另计。令 K 为候选数量。索引查询和已知类型的访问耗时为 O(1)，销毁、按活跃索引复制和访问器分派的额外开销为 O(K)。

compiler/tests/corpus/variant/dispatch.cpp 中的 `Plan` 占 3 个 VM 单元。下表使用 451b472 的编译器加基类推导、cv 排序修正和当前脚本头本地测量，包含入口、候选切换、访问器和作用域退出时的析构。构造方案与优化器变化会影响具体数字。

| evaluate 参数 | 分支 | -O0 | -O1 | -O2 |
| ---: | --- | ---: | ---: | ---: |
| 8 | 保留 monostate | 150 | 124 | 39 |
| -1 | 切换到 Wait | 246 | 206 | 61 |
| 3 | 切换到 Use | 286 | 238 | 76 |

联合访问逐个检查各自索引，最坏情况下的索引检查次数与候选数量之和成正比，未内联时每层还要转发参数。编译器需要实例化所有组合，组合数量为各候选数量的乘积。下表统计整个程序入口的消耗，包含所有访问、状态更新及构造析构。

| 文件（位于 compiler/tests/corpus/variant） | 组合数量 | 调用次数 | -O0 | -O1 | -O2 |
| --- | ---: | ---: | ---: | ---: | ---: |
| transitions.cpp | 3 × 2 | 8 | 3915 | 3293 | 1006 |
| cartesian.cpp | 2 × 2 × 2 | 8 | 4467 | 3735 | 1719 |

```sh
advcc -O2 --entry evaluate --arg 3 --stats --run compiler/tests/corpus/variant/dispatch.cpp
python3 compiler/tests/differential.py --advcc build/advcc/advcc --suite variant --suite modern --check-headers --ubsan --cxx g++ --cxx clang++
```
