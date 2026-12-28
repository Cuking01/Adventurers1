# 用 advcc 组合策略

完整团队策略仍然可以直接编译为一个 ADVM 映像。需要复用单英雄策略时，可以把各翻译单元编成内存对象，再用一个普通的团队入口调用它们。两种写法共享同一套优化器、VM、预算和映像格式。

## 命令行示例

从仓库根目录运行下面的命令。示例不访问真实战斗数据。

```sh
build/advcc/advcc -O2 --run --arg 5 --repeat 3 compiler/examples/team/direct.cpp
build/advcc/advcc -O2 -o build/advcc/team.advm compiler/examples/team/team.advlink
build/advcc/advcc --run --arg 5 --repeat 3 build/advcc/team.advm
```

两次运行依次输出 10802、10904、21106。为方便核对，示例将获胜槽位、得分和累计提案数打包到一个整数中。第二次决策同分，由仲裁函数选择左侧。第三次决策右侧胜出。

compiler/examples/team/team.advlink 使用 UTF-8 文本，每行一条指令。允许空行和以 # 开头的整行注释。

| 指令 | 含义 |
| --- | --- |
| `module first policy.cpp suggest` | 给 policy.cpp 建一个名为 first 的实例，导出 suggest。文件路径相对清单，可用双引号包含空格。其余名字均为此实例私有 |
| `bind team.left first.suggest` | 将 team 中的外部声明 left 绑定到 first 的导出 suggest。使用前先声明导入方实例 |
| `entry team.decide` | 选择一个导出函数作为唯一入口 |

同一份清单中路径拼写和导出集合相同的源文件只编译一次。每条 module 指令都会分配独立的代码与全局存储，局部 static 也各有一份。示例中的两条 policy.cpp 声明各自维护 turns，通过显式绑定共同访问 board 中的 serial、proposals 和 bonus。实例间没有安全隔离，脚本都能使用同一块数据内存。

链接诊断会定位到对应的清单行。绑定目标不存在、签名不匹配等问题指向使用方的 `bind`，缺少绑定时指向该实例的 `module`，入口错误指向 `entry`。源文件里的语法和类型错误仍显示源码位置。

跨平台共享清单建议用 `/` 分隔目录。带引号的 Windows 路径可以写作 `"team\\policy one.cpp"` 或 `"team\policy one.cpp"`。引号内只对双引号和反斜线转义，其他字符前面的反斜线按原样保留。为兼容 UNC 路径，开头两个或四个反斜线都表示两个，单个根分隔符直接写一个。文件名中的双引号写作 `\"`。路径的结束引号与后面的导出名之间需要空白。未加引号的路径不处理转义。

`-I`、`-D` 和 `-U` 对每个翻译单元分别生效，各单元预处理状态相互独立。`--emit-ir`、`-S` 和 `--stats` 观察链接后的整体程序。清单自行指定入口，不能与 `--entry` 或 `-E` 同用。磁盘上只需源文件、清单和可选的最终 ADVM，无需中间对象文件。

## C++ 宿主接口

头文件在 compiler/include/advcc/link.hpp。以下示例直接在内存中构建两个模块。宿主还可在不同方案中复用同一份 Object，链接过程中需保持这些对象存活。链接后得到的 Compilation 独立拥有全部数据。

```cpp
#include "advcc/link.hpp"
#include "advcc/image.hpp"
#include <array>

advcc::Image makeStrategy() {
    std::array<std::string, 1> exports{"suggest"};
    auto policy = advcc::compileObject(
        {"policy.cpp", "int n; int suggest(){ return ++n; }"}, exports);
    exports[0] = "decide";
    auto team = advcc::compileObject(
        {"team.cpp", "extern int pick(); int decide(){ return pick(); }"}, exports);
    std::array plan{
        advcc::LinkInstance{"entry", &team, {{"pick", {"hero", "suggest"}}}},
        advcc::LinkInstance{"hero", &policy}
    };
    return advcc::buildImage(advcc::link(plan, {"entry", "decide"}, 2));
}
```

每个对象可以有自己的全局初始化和 `void init()`。链接器按依赖顺序生成一个初始化入口。普通决策入口没有特别的仲裁语义，调用顺序和同分规则均由源程序决定。装载同一个 ADVM 得到新实例时，重新执行一次初始化。复现中间某步还需要相同的输入和此前的状态。

## 接口约束

- 用带 `extern` 的函数原型或无初始化器的数据声明导入。函数原型若在本单元还有定义，以本地定义为准。普通前置声明用于本地声明顺序，不自动成为导入。SYS 由宿主预先声明，所有模块使用相同表。
- 导出名必须唯一，允许命名空间限定名。重载集合可通过具名包装函数提供单一签名。文件级 static、非静态成员、仅限编译期调用的函数不能导出。未绑定的导入在链接阶段报错，包括没有被实际调用的显式导入。
- 接口支持标量、枚举、指针、引用、数组、函数指针和简单数据记录。记录需有完整定义，支持非虚继承，按顺序检查各基类的类型、偏移和访问级别。每一层仍须满足数据记录的限制。允许普通记录声明或继承构造函数，例如 std::span 和 std::string_view。记录有无构造函数也是接口的一部分。当前不接受多态类型、自行声明复制或移动构造函数或析构函数的记录、带构造函数的联合体、嵌套类或闭包出现在跨模块类型中。模块内部仍可以使用这些特性。类型检查比较限定符、数组形状、记录名、字段布局、访问权限与 mutable 限定等。这里不比较成员函数体和默认值。
- 枚举需要稳定的限定名，不能在接口中使用匿名枚举或局部枚举。两端要使用相同的作用域规则、底层类型和固定底层类型标记。按声明顺序比较每个枚举项的名字和求值后的 64 位值。例如同一个 `cast` 分别写成 `1 + 2` 和 `3` 可以链接，若其中一方写成 `2` 则拒绝绑定。建议分发同一份声明头，避免队员和仲裁器对行动编号的理解不同。
- 先链接，后优化。没有磁盘 `.o` ABI、C++ Modules 和跨翻译单元的自动 inline 实体合并。共享状态应放进单独模块显式绑定。IR 重定位、初始化环处理与错误检查见 docs/advcc-link.md。

compiler/tests/object_test.cpp 同时核对重复实例、私有静态变量、跨模块回调、虚表、初始化顺序、导入类型错误以及映像重载。compiler/tests/cli.py 从含有空格和非 ASCII 字符的目录运行完整示例，并验证失败时已有映像保持不变。

## 函数重定位与成员调用

对象的 functionCells 登记全局存储里的函数指针。每个登记过的单元低 32 位是从 1 开始的函数编号，上半部保留成员函数接收对象的有符号偏移。普通回调和虚表函数项的偏移为零。只有全零单元表示空指针。链接、O2 的函数裁剪和参数传播都按这条约定解析，避免重新编号时覆盖多继承引入的偏移。数据成员指针只有偏移，不在此表里。全局数据指针仍按整个单元解析。

compiler/tests/object_test.cpp 的 adjustedMethods 检查同一模块实例化两份时的正负偏移。compiler/tests/corpus/method_pointers/preload.cpp 检查较早的动态初始化能否看到后面声明的静态成员函数指针表。

compiler/tests/object_test.cpp 的 mixedRelocations 在同一记录中保存形似成员指针的普通整数、导入数组内部及尾后地址、带接收对象偏移的成员函数指针和普通导入函数指针。两份英雄对象分别绑定同一提供方或不同提供方。对 constexpr、constinit、const 及普通可变表各用三档优化，重载映像后连续执行 128 次，验证写入是否只影响绑定的实例和普通整数是否保持原值。

## 五个策略实例

compiler/examples/lineup/lineup.advlink 演示一个团队入口复用五份独立状态。它会编译一次 policy.cpp，再把五个实例的 propose 分别绑定到一张回调表。替换清单中的某个源文件就能换掉一个位置的策略，保留相同的提案接口即可。

```sh
build/advcc/advcc -O2 --arg 31 --repeat 4 --run -o build/advcc/lineup.advm compiler/examples/lineup/lineup.advlink
build/advcc/advcc --arg 17 --repeat 4 --run build/advcc/lineup.advm
```

输入的低五位表示哪些槽位有人。31 表示满员，17 只保留第一个和第五个位置。团队入口走访全部在场英雄，先比较提案紧急程度，再比较队伍预设的优先级，相同时保留较早的槽位。输出的十位是从 1 开始的槽位，个位 1 表示普攻，2 表示施法，0 单独表示全队等待。两次启动各自从初始状态开始，依次得到 `42 32 22 52` 和 `0 51 51 52`。

策略中的四步循环仅用于模拟提案和校验状态隔离。仲裁和表现编码都由脚本决定，VM 没有内置英雄或编队概念。compiler/tests/cli.py 用三档优化验证所有 32 种占位组合和映像重载。

compiler/tests/link_differential.py 还会在同一个实例中按格雷码顺序切换占位，每次只改变一个槽位。128 次连续决策覆盖全部组合四遍，离场期间该位置不接收调用，重新出现时沿用原状态。对照程序分别按一个翻译单元和独立翻译单元构建，再比较三档 advcc 输出与保存并重载后的结果。

### 只替换第三个位置

把 compiler/examples/lineup 整个目录复制到 build/lineup。保留仲裁器和原策略，在副本中新建 UTF-8 文件 `冰棍 自定义.cpp`。

```cpp
#include "proposal.hpp"
#include <array>

Proposal propose(unsigned) {
    static unsigned decisions;
    std::array<unsigned, 4> actions = {0, 2, 1, 2};
    return Proposal{actions[decisions++ % 4], 5};
}
```

只把副本中 lineup.advlink 的 `module c` 一行改为 `module c "冰棍 自定义.cpp" propose`。保留 `bind team.third c.propose`，这样仲裁器仍通过同一个函数接收第三个位置的提案。

```sh
build/advcc/advcc -Wall -O2 --run --arg 5 --repeat 8 build/lineup/lineup.advlink
```

只让第一、第三个位置在场。第一次两人都等待。之后第三个位置以较高紧急度依次提议施法、普攻、施法。八次结果为 `0 32 31 32 0 32 31 32`。如果没有修改清单，前三次会是 `31 32 11`。

## 选出两个救助目标

compiler/examples/rescue/rescue.advlink 把观测回放、目标评分和治疗者轮换分成三个模块。team.cpp 循环读取六组固定观测，不依赖游戏接口。想替换评分规则时，只需让新模块用同一份 party.hpp 提供 `Targets prioritize(const Party&)`，再更换清单里 targets 的文件路径。

```sh
build/advcc/advcc -O2 -o build/advcc/rescue.advm compiler/examples/rescue/rescue.advlink
build/advcc/advcc --run --repeat 12 --stats build/advcc/rescue.advm
```

triage.cpp 跳过倒地和满血的槽位。它用 `std::transform_reduce` 计算缺失生命值加十倍危险等级，再用 `std::ranges::partial_sort` 排出最多两个目标。同分时选较小的槽号，不依赖排序的稳定性，也不读取未排序的部分。rotation.cpp 从上次成功出手的下一位开始轮询三名治疗者。无人可救或无人就绪时，观测继续前进，轮班位置保持不变。

输出的百位是治疗者，十位和个位分别是主次目标，编号都从 1 开始。个位为 0 表示只有一个目标，整个结果为 0 表示等待。前十二次依次输出 `140 0 314 0 132 242 340 0 114 0 232 342`。第七次与第一次看到的情况相同，但轮到第三名治疗者出手。重新启动进程加载同一映像会从 140 开始。

compiler/tests/link_differential.py 用 C++20 原生程序和固定的十二步周期交叉检查 128 次决策，并分别验证三档优化的单文件、链接和映像重载路径。每档链接映像按实测静态指令数、初始化费用和单步峰值重新运行。初始化费用为零。静态上限或单步预算减少一条时，测试还会检查失败发生的位置及先前已输出的结果。

## 传递连续范围并保留空位

compiler/examples/salvo/salvo.advlink 使用三个模块。team.cpp 拥有五个位置的数组，replay.cpp 通过 `std::string_view` 接收观测并写入 `std::span<Enemy>`，choose.cpp 在 `std::span<const Enemy>` 上选取一个连续区间。返回的 Aim 由构造函数初始化，包含原数组的子视图和有效伤害。所有视图共用原存储，跨模块传递不会延长数组寿命。这里在 decide 返回前就读取了结果。

```sh
build/advcc/advcc -O2 --run --repeat 6 compiler/examples/salvo/salvo.advlink
```

宽度为 3，单个位置最多承受 4 点伤害。优先选有效伤害总和最高的区间，同分取左侧。百位是起始位置，末两位是伤害，无有效伤害时返回 0。六次输出为 `107 308 0 304 112 104`。第四次的 `03005` 只有第二、第五位存活。覆盖第五位的区间从第三位开始，无法同时命中第二位。

compiler/tests/link_differential.py 还枚举五个位置各有 0 到 2 点生命、区间宽度 0 到 6、单点伤害 0 到 3 的 6,804 种组合。参考实现根据前缀和计算所有区间的伤害。逐次核对返回视图的长度、相对原数组的起始位置和总伤害。
