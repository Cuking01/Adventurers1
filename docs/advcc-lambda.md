# advcc 的 Lambda 与捕获

在一次决策里反复使用同一套评分规则时，可以把系数按值保存，把需要累计的统计量按引用接入。下面的闭包始终使用创建时的系数，两次调用都会更新同一个计数器，程序返回 127。

```cpp
int main() {
    int bonus = 3, calls = 0;
    auto score = [bonus, &calls](int hp) {
        ++calls;
        return hp + bonus;
    };
    bonus = 10;
    int a = score(9);
    int b = score(2);
    return a * 10 + b + calls;
}
```

## 选择捕获方式

| 写法 | 保存的内容 | 生命周期和修改 |
|---|---|---|
| `[x]` | 创建闭包时复制 x，内建数组按元素复制 | 默认只读。加 `mutable` 可修改非 const 副本，原对象保持原值 |
| `[&x]` | x 所指对象的地址 | 访问原对象。闭包复制后仍共用它 |
| `[x = expr]` | 用 expr 按 auto 规则推导并初始化字段 | 支持 `[x = std::move(x)]` 和不可移动对象的直接构造 |
| `[&x = expr]` | expr 所指对象的地址 | expr 必须是左值 |
| `[this]` | 当前对象的指针 | 受原成员函数的 const 限制 |
| `[*this]` | 当前对象的副本 | 执行该类的复制构造，闭包拥有副本 |
| `[=]`、`[&]` | 按值或按引用捕获实际引用到的外层自动变量 | 隐式访问非静态成员时，两种默认方式都保存 this 指针 |

引用捕获和 this 指针都不会延长原对象的寿命。返回闭包或把它存到全局时，先确认被引用的对象能活到最后一次调用。把栈内局部对象的引用留给下一次决策会产生悬空引用，VM 的内存边界检查无法判断对象是否仍然存活。

局部 static 和全局变量共用实例里的固定存储。仅在 `sizeof` 或 `decltype` 中提及外层局部名，不会为它额外构造一份副本。无捕获的 `[]` 可转换为相符的函数指针。带默认捕获的 Lambda 即使最终没有实际字段，也不能做这种转换。需要保留捕获时，可以让函数模板接收闭包。

## 内层作用域

捕获初始化式在外层环境求值。比如 `[x = x + 1, original = x]` 里的两个右侧 x 都指向外层变量。参数、局部声明、条件声明、循环变量和结构化绑定会在各自的作用域内遮挡同名的外层变量。

内层 Lambda 通过外层闭包访问变量。外层按值保存时，内层引用的是外层对象中的副本。外层按引用保存时，内层仍可访问原对象。下面两次调用返回 5 和 6，函数里的 seed 始终是 4。

```cpp
int main() {
    int seed = 4;
    auto next = [=]() mutable {
        auto step = [&seed] { return ++seed; };
        return step();
    };
    int a = next();
    int b = next();
    return a * 100 + b * 10 + seed;
}
```

## 初始化顺序

advcc 先按书写顺序处理显式捕获，再按首次可能求值的使用顺序处理隐式捕获。每个字段完成初始化后才处理下一个字段。同一变量被反复读取时只生成一次捕获。需要析构的字段按逆序销毁。

例如 v.n 起初为 3，`[v, saved = ++v.n]` 先复制 v 再执行自增。闭包中的 v.n 为 3，saved 和原来的 v.n 都为 4。若脚本还需由其他 C++17 工具链编译，建议把会相互影响的操作拆成独立语句。[C++17 工作草案的捕获规则](https://timsong-cpp.github.io/cppwp/n4659/expr.prim.lambda.capture)未规定闭包字段之间的声明顺序。

## 实现与回归

compiler/src/cpp/lambda.cpp 负责捕获分析、闭包布局和调用运算符实例化。布局阶段只探查类型。运行时将初始化式的结果直接写到目标字段，返回闭包时也可以直接使用调用方的结果槽。只有显式复制闭包或捕获已有对象等实际需要副本的路径才要求可用的复制构造。

## 泛型调用

```cpp
int main() {
    int total = 0;
    auto score = [&total]<int weight = 1>(auto... parts) {
        total += weight * (0 + ... + parts);
        return total;
    };
    score(1, 2);
    return score.operator()<3>(4, 5);
}
```

示例返回 30。显式模板形参、auto 形参和尾部参数包复用函数模板的推导、替换与实例缓存。写出 `f.operator()<int>(x)` 可以显式指定类型。在依赖对象上可写 `f.template operator()<int>(x)`。无捕获的模板 Lambda 也能通过目标签名推导实例并转换成函数指针。外层函数的参数包可以用 `[xs...]` 复制或用 `[&xs...]` 引用。

普通 Lambda 在解析时已有完整语法树。泛型闭包在初始化时先按词法作用域识别捕获候选，调用或按目标签名转换时才解析具体函数体，部分错误到这一步才报告。依赖类型的复杂局部声明、嵌套泛型闭包的同名遮挡和未求值表达式仍可能影响隐式捕获。复制有副作用的对象时建议明确写出要捕获的对象。暂不支持包的初始化捕获和在常量求值期间执行闭包。

compiler/tests/corpus/captures、compiler/tests/corpus/lambda、compiler/tests/corpus/packs 和 compiler/tests/corpus/modern 使用 GCC、Clang 对照 advcc 各优化档。compiler/tests/cpp_test.cpp 与 compiler/tests/diagnostics_test.cpp 单独验证字段顺序、析构顺序和错误诊断。

### C++23 的静态 Lambda

接受 `[](int x) static { return x + 1; }` 和带显式模板参数的静态 Lambda。它们与普通无捕获 Lambda 共用无接收者的调用约定，不能有捕获列表项、默认捕获或 mutable。可转换成签名匹配的函数指针。这里的 static 不增加 VM 存储，也不改变函数内局部 static 的寿命。

### 参数包初始化捕获

C++20 写法 `[...copy = values]` 为每一项产生独立的初始化捕获，`[&...refs = values]` 为每一项保留引用。可在初始化器内转换类型、调用函数或用 std::forward 移动对象。初始化器在外层环境中求值，新捕获的包名只在闭包内可见。空包也能用 sizeof... 和有初值的折叠。见 compiler/tests/corpus/modern/init_pack.cpp 与 compiler/tests/corpus/modern/init_pack_forward.cpp。

## 尾置返回类型

普通函数、成员函数和 Lambda 可写 `-> auto`、`-> auto&`、`-> auto&&`、`-> auto*` 或 `-> decltype(auto)`。最后一种不能再叠加 const、指针或引用修饰符。

例如 `[](auto& x) -> decltype(auto) { return (x.count); }` 可以用来修改原字段。去掉 return 后的括号，返回类型将采用字段声明的类型。对未加括号的形参名，返回类型同样取其声明类型，在按值接收参数时需特别留意局部对象的生命期。

样例位于 compiler/tests/corpus/decltype/trailing_exact.cpp、compiler/tests/corpus/decltype/placeholders.cpp 和 compiler/tests/corpus/decltype/result_ref.cpp。

## 编译期函数指针

无捕获 Lambda 可以初始化类型明确的 constexpr 函数指针。目标签名也可为泛型 Lambda 确定形参类型。普通无捕获 Lambda 还能用一元加号显式取得函数指针，例如 `constexpr auto twice = +[](int n) { return 2 * n; };`。带默认捕获标记的闭包即使恰好没有捕获字段，也不能这样转换。

常量表中的指针通过函数符号保存，最终编号由链接和后端确定。推断函数指针的返回类型时，编译期求值器需要能从表达式确定类型。包含多条语句的函数体建议显式写出返回类型。

样例位于 compiler/tests/corpus/constant_callbacks/lambda_pointer.cpp、lambda_table.cpp、lambda_reference.cpp 和 lambda_factory.cpp。
