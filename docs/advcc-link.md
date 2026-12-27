# advcc 的 IR 模块链接

CLI 示例和 C++ 源码编译接口见 docs/advcc-modules.md。这里说明自定义前端或生成器怎样构造可重定位 IR，接口位于 compiler/include/advcc/link.hpp。

## 输入与结果

`advcc::link(instances, entry, optimization)` 接收一组有序的 `LinkInstance` 和一个显式的 `LinkTarget` 入口，返回与单文件编译相同的 `Compilation`。每个实例有独立名字、一个只读的 `Object` 指针和一张导入绑定表。对象必须在链接调用期间保持有效，返回结果拥有自己的函数和数据。

~~~cpp
#include "advcc/link.hpp"
#include <array>

advcc::Compilation compose(const advcc::Object& team, const advcc::Object& policy) {
    using advcc::LinkInstance;
    const std::array instances{
        LinkInstance{"team", &team, {{"left", {"a", "choose"}}, {"right", {"b", "choose"}}}},
        LinkInstance{"a", &policy},
        LinkInstance{"b", &policy}};
    return advcc::link(instances, {"team", "decide"}, 2);
}
~~~

这里团队模块用 left 和 right 两个本地名字导入不同实例的 choose。即便两个实例指向同一个 Object，它们也各自获得一份代码和全局数据。需要共享的变量可以由另一实例导出，两个策略都绑定到它。所有实例共享一块 VM 内存，私有符号只控制名字可见性。

## 对象约定

- `Object::module` 保存优化前的 IR。可只含数据，单个模块的 `entry` 字段会被忽略。每个实例的 SYS 表必须完全相同，包括顺序、名称、参数、返回类型和 `stable` 标记。
- `Object::symbols` 只列导出及导入符号，其余定义私有。实例名在本次链接中唯一，符号名在本对象内唯一，名字均不能为空。不同实例可以导出同名符号。同一定义可以有多个导出名。
- 每条导入都要在 `bindings` 中绑定到一个具体实例的导出。没有按同名自动配对或从其他实例的导入继续转发。入口也必须直接指向导出的函数。
- `Symbol::type` 是前端提供的 ABI 类型键。链接器按原文比较，同时检查种类、数据宽度、函数结果和各项 IR 形参类型。前端负责把引用方式、限定符、对象布局等 IR 标量类型没有保留的信息编码进键。链接器不会推断原语言的类型转换规则。
- `Object::initializer` 默认为 `ir::none`。有动态初始化时填本模块内已定义的 `void()` 函数编号。

| 符号种类 | index | cells | imported 为真时的占位 |
|---|---|---|---|
| function | 从 0 开始的函数编号 | 0 | 签名完整且入口块以 trap 终止的有效 IR 函数 |
| data | 从 1 开始的全局地址 | 大于 0 的单元数 | 连续的全零区间 |

占位函数和占位数据只用于描述本地引用。每条导入使用独立的占位实体，不能与导出重叠。链接时移除这些实体，再按实例输入顺序和各自内部顺序布置实际函数及全局单元。

## 重定位

可达基本块中的 `Kind::call` 和 `Kind::function` 按函数编号重写，`Kind::global` 按全局地址重写。导入数组的各单元映射到提供方同一偏移。间接调用的目标通过取地址指令或存储中的指针值传递。普通常量即使碰巧等于旧编号也保持原值。

`functionCells` 和 `globalCells` 都记录从 **0** 开始的 `module.globals` 下标。单元里的值从 **1** 开始，0 表示空指针。

- 函数表的单元值 3 代表本模块的函数编号 2。例如，虚表第一个槽在 `globals[4]`，内容为 3，就把 4 登记到 `functionCells`。
- 数据指针的单元值 3 代表本模块内的 `globals[2]`，指向导入区时会解析为提供方的地址。
- 同种记录允许重复。单个位置不能同时登记两种指针，也不能在已删除的导入占位区内登记。所有非零目标必须在原对象范围内。

## 初始化和优化

每个显式绑定都产生一条从使用方到提供方的依赖，即使该导入稍后会被优化掉。链接器先将环缩成一个分组。只有静态数据和普通函数的环可以通过，环内任何实例带动态初始化都会报错，包括自环。无依赖分组深度为 0，其他分组深度是所有直接依赖的最大深度加 1。所有初始化函数按深度从小到大执行，同一深度按实例输入顺序执行。静态数据已在执行前装入。

没有初始化工作时结果的 `initializer` 为 `ir::none`，只有一个时直接引用该函数，有多个时生成汇总调用的 `$initialize`。实例内原有的函数名加上 `实例名::` 前缀，方便追踪诊断。宿主按通常的初始化和决策流程执行最终程序。

链接器先检查各对象并完成所有引用修补，再对整个程序验证、优化。优化级别 2 会进一步清除不可达函数并修补函数表。对象或绑定错误抛出 `std::invalid_argument`，下标空间耗尽抛出 `std::length_error`。VM 的内存和指令容量仍由映像装载、实例配置等后续步骤检查。

实现位于 compiler/src/link.cpp，纯 IR 测试位于 compiler/tests/link_test.cpp。
