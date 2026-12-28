# advcc 链接器与中间文件

公共接口见 compiler/include/advcc/link.hpp。命令行示例见 docs/advcc-modules.md。可独立构建的宿主示例位于 compiler/examples/embedded。

## 内存接口

~~~cpp
std::array inputs{
    advcc::compileObject({"entry.cpp", "int score(int); int decide(){return score(6);}"}),
    advcc::compileObject({"score.cpp", "int score(int x){return x*7;}"})};
auto program = advcc::link(inputs, {"decide", 2});
auto image = advcc::buildImage(program);
~~~

compileObject 接收 Source 和可选的 CompileOptions。它保留未优化的 IR、全局初值、初始化步骤、外部符号和重定位信息。预处理、模板实例化、常量求值和前端诊断在此阶段完成。单文件 compile 与多文件共用链接路径。link 的第二个参数选择入口和优化档，第三个可选参数是按顺序排列的 Archive 序列。输入对象在链接期间只读，可以重复链接。运行时只需要 ADVM。

所有参与对象必须声明一致的 SYS 表。未引用的函数原型和 extern 数据不分配占位。已生成函数体中的外部引用必须能解析，即使后续优化可能删除整个函数。默认 libnew.a 按空 SYS 表构建，宿主若自定义了 SYS 表，需要用相同的 CompileOptions::systems 重新编译分配器。函数和数据按限定名称匹配，函数重载键包括形参类型与成员限定，另校验返回类型和 IR 调用形状。按值记录包含布局信息，经指针或引用访问记录时按类型名和模板实参匹配，允许不完整类型。数组最外层长度由存储宽度校验，未知长度的外部数组只用一个元素占位。内部链接的符号不进入外部查找。

链接器按归档索引挑选满足当前未解析引用的成员，按成员在库中的位置布置对象。它拒绝重复强定义。相同的可合并定义取最右侧一份，丢弃其余定义的存储和初始化步骤。相同外部 inline 函数或函数模板特化的局部静态对象与初始化守卫按函数身份和声明次序合并。定义必须满足单一定义规则，链接器不比较函数体是否等价，也不能发现所有跨文件类型不一致。

每个对象建立函数号和全局地址映射。代码中的直接调用、函数取址和全局引用按映射重写。数据初值只修补显式标记的函数、数据及尾后地址单元。尾后地址先映射前一单元再加一，成员函数指针保留接收者调整量。普通整数即使与旧地址相同也不参与修补。全局地址从 1 开始，函数指针存函数编号加一，空指针为零。

全部引用解析和初始化顺序确定后，优化器可以看到闭合的调用图、数据初值和实际入口，再生成 VM 代码。优化档无需与 -c 时相同。链接期间同时持有选中对象和合并后的 IR，适合小型脚本。VM 最终指令上限不限制编译期间内存占用。

## 文件格式

使用二进制流调用 writeObject、readObject、writeArchive、readArchive。磁盘格式仅供 advcc 工具链使用，不能交给平台原生链接器。固定头共 24 字节，多字节整数均为小端。

| 偏移 | 字段 | 约束 |
| --- | --- | --- |
| 0 | 4 字节魔数 | ADVO 对象或 ADVA 归档 |
| 4 | uint32 版本 | ADVO 2，ADVA 1，分别演进 |
| 8 | uint64 载荷长度 | 对象最多 64 MiB，归档最多 256 MiB |
| 16 | uint32 CRC32 | 只覆盖载荷，与 zlib.crc32 一致 |
| 20 | uint32 保留 | 必须为零 |

对象依次保存符号、SYS、全局单元、函数与基本块、初始化步骤和三组重定位索引。整数标签和布尔值各占一字节，序列长度、字符串字节数和索引为 32 位，数据单元为 64 位。具体字段顺序由 compiler/src/object_io.cpp 的 objectFields 统一读写。格式不转储宿主结构体、指针、路径或时间戳。IR 标签编号、符号标识或布局不兼容时提升对象版本并重新编译。

归档目录记录各成员的文件名、外部定义键列表和对象字节数，随后按顺序存储完整 ADVO 文件。读入时检查外层校验、目录、成员头和边界。选中成员时才反序列化 IR、核对导出键和内部校验。归档格式未改动时仍需检查内部对象版本。遇到不兼容版本应重新生成对象并重建归档。CRC 用于发现文件损坏，不提供来源认证。只向工具链提交可信的编译产物。

## 回归入口

compiler/tests/archive.py 覆盖分离编译、归档索引、成员选择、版本与损坏诊断、链接顺序及多档映像对照。compiler/tests/object_test.cpp 和 compiler/tests/link_test.cpp 检查内存表示与重定位。compiler/tests/link_differential.py 对照宿主 C++。tools/test-advcc-targets.py 跨平台比较对象、归档和程序映像。
