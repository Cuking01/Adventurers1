# advcc 多文件编译

每个 .cpp 单独预处理和编译。多个翻译单元可以共享声明、函数和数据。程序只需要一个决策入口，默认先找 decide，再找 main。编译器没有队伍、英雄或槽位的概念。

## 直接运行

在仓库根目录按 docs/advcc.md 构建工具。下面的命令在同一个实例中连续决策三次，预期输出 31、32、11。

~~~sh
build/advcc/advcc -O2 --run --arg 5 --repeat 3 compiler/examples/lineup/arbiter.cpp compiler/examples/lineup/policy.cpp
~~~

compiler/examples/lineup/arbiter.cpp 用函数指针表调用五个候选函数。compiler/examples/lineup/policy.cpp 通过五个模板特化分别保存调用次数。替换一种策略时只需更换对应函数的实现。不同位置也可以使用同一种类型的多个对象，或者直接共用一份状态。

例如，复制示例目录后删除 policy.cpp 中的 third 定义，另建 third.cpp。这个版本让第三个位置总是提出紧急施法。

~~~cpp
#include "proposal.hpp"

Proposal third(unsigned) { return Proposal{2, 2}; }
~~~

把 third.cpp 加在前述命令的两个源文件之后。输入 5 时三次都应返回 32。若忘记删除旧定义，链接器会报告重复定义。

## 分开编译和归档

以下命令在 build/advcc 目录执行。只要头文件和实现没有变化，就可以复用 policy.o 和 libpolicy.a。

~~~sh
cd build/advcc
./advcc -c ../../compiler/examples/lineup/arbiter.cpp ../../compiler/examples/lineup/policy.cpp
./advar rcs libpolicy.a policy.o
./advar t libpolicy.a
./advcc -O2 arbiter.o -L. -lpolicy -o lineup.advm
./advcc --run --arg 5 --repeat 3 lineup.advm
~~~

- 单个源文件可用 `-c -o path/name.o` 指定输出。多个文件默认写入当前目录，基名冲突时应分开调用。优化档在最终链接时选择。
- `advar rcs` 按文件名替换或追加成员。替换保留原位置，未列出的成员保留。要从零重新打包，请使用新归档。用 `advar x libpolicy.a policy.o` 提取指定成员，省略成员名则全部提取到当前目录。
- `-I` 设置头文件目录，`-L` 设置库目录，可多次指定。`-lpolicy` 搜索 libpolicy.a，优先查找显式目录，再查安装目录 share/advcc/lib 和可执行文件旁的 lib。当前目录需显式传 `-L.`，也可直接写归档路径。`-nostdlib` 关闭内置库搜索，`-nostdinc++` 独立控制头文件搜索。
- 使用默认动态分配器时在输入末尾写 `-lnew`。只做声明、没有调用时无需链接。自定义分配器及旧版定长池用法见 docs/advcc-allocator.md。

## 符号与顺序

头文件中可以放普通函数声明和 extern 变量声明，定义放在一个 .cpp 中。仅声明且未引用的实体不需要定义。普通外部定义重复会报错。命名空间可用于组织接口，编译器不会自动添加。文件私有实现使用 static 或匿名命名空间。同一个头文件中的外部 inline 定义和相同模板特化共享身份，函数内的局部 static 也共享。

先列出全部 .cpp 和 .o，再列出库。普通输入一定参与链接，相互引用不受排列限制。库按从左到右搜索，引用方放在提供方之前。例如 a 依赖 b 时使用 `advcc main.o -la -lb`。每个库会处理成员间的新引用，离开库后不回头。同一库不能重复列出。没有分组扫描、整库强制装入或库依赖环诊断。只含初始化副作用、没有被引用符号的库成员不会自动装入，需要无条件运行时直接列出对应 .o。入口和 init 从已装入的对象中选择。

所有静态初值先就位。动态初始化按链接顺序从右向左，库内按归档成员逆序，每个翻译单元内部按声明顺序。合并的 inline 变量只在最右侧定义的位置执行一次初始化。最后调用一次可选的 void init()。不会根据动态依赖重排或执行全局析构。循环依赖和读取尚未动态初始化的值由脚本作者处理。

## 其他示例

以下命令从仓库根目录执行。

~~~sh
build/advcc/advcc --run --repeat 3 --arg 5 compiler/examples/team/arbiter.cpp compiler/examples/team/policy.cpp compiler/examples/team/board.cpp
build/advcc/advcc --run --repeat 3 compiler/examples/rescue/team.cpp compiler/examples/rescue/triage.cpp compiler/examples/rescue/rotation.cpp
build/advcc/advcc --run --repeat 3 compiler/examples/salvo/team.cpp compiler/examples/salvo/choose.cpp compiler/examples/salvo/replay.cpp
~~~

team 展示两个独立对象和共享计数，输出 10802、10904、21106。rescue 跨文件传递聚合对象，输出 140、0、314。salvo 使用字符串视图和可写数组，输出 107、308、0。

原有 .advlink 清单已移除。迁移时将别名改为真实的声明和定义，将重复加载同一模块改为显式对象或模板特化。宿主接口与格式见 docs/advcc-link.md。
