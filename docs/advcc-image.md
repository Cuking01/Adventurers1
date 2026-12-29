# ADVM 程序映像 0.0.2

供独立工具之间交换已链接程序。用二进制模式打开流，调用 compiler/include/advcc/image.hpp 中的 writeImage、readImage。一个流只装一个映像。指令集和执行语义见 [战术 VM](strategy-vm.md)。文件不含源码、运行中内存、宿主函数或计费配置。

## 编码

多字节整数采用小端序。以下各行连续写入，不插入对齐填充。版本字段采用 docs/strategy-vm.md 第 7 节的 8/8/16 位编码。u8、u32、u64 分别占 1、4、8 个八位字节。

| 顺序 | 字段 |
|---|---|
| 固定头 | ASCII 的 ADVM，接 u32 版本 0.0.2 |
| 执行入口 | u32 入口函数号、u32 初始化函数号、u32 扩展掩码 |
| 计数 | 依次为指令数、函数数、全局单元数、栈单元数（零表示默认），各 u32 |
| 入口签名 | 一个签名 |
| 函数表 | 每项含 u32 入口 PC、u32 帧单元数、名称 |
| 全局初值 | 每单元一个 u64，第一项对应 VM 地址 64 |
| 代码 | 每条 40 字节，第一条的 PC 为 0 |

- 函数号为函数表的零基下标。初始化函数约定为 void()，用 0xffffffff 表示没有初始化函数。函数指针值等于函数号加一。
- 名称为 u32 字节数和相应的字节串，无末尾零，禁止 ASCII 控制字符。建议使用 UTF-8。
- 签名含 u8 返回类型、u32 参数个数和逐个参数的 u8 类型。类型 0 至 5 依次为 void、i64、u64、f64、pointer、mask。只有返回类型允许为 void。非 void 结果和每个参数各占一单元。
- 扩展位 0 至 7 依次表示复合指令、数值工具、平方根、位操作、整数比较跳转、位序置换、浮点取整和连续写入。其余位为零。

## 指令

指令由 u8 操作码、两个 u8 寻址模式对、一个保留零字节、u32 控制字段、四个 u64 操作数载荷组成。每对的低四位描述前一个操作数，高四位描述后一个。寻址模式 0 至 5 依次为未使用、局部、间接、绝对、间接绝对、立即数。未使用的模式和载荷均须为零。

操作码从 0 起依次编号，固定顺序如下。实现维护独立编码表，修改 C++ 枚举的声明顺序不会改变文件。

```text
MOV LEA ADD SUB MUL NEG UDIV SDIV UREM SREM AND OR XOR NOT SHL SHR SAR
FADD FSUB FMUL FDIV FNEG I2F U2F F2I F2U EQ NE SLT ULT SLE ULE FEQ FLT FLE
JMP JZ JNZ CALL RET SYS NOP TRAP CMOV SEL IADD3 IMAD LOP3 FMAD
SMIN SMAX UMIN UMAX FMIN FMAX FABS FTEST FSQRT GETPC JMPR CALLR GETSP GETBUDGET
POPCNT CLZ CTZ ROTL ROTR BFE SBFE BFI BSET BCLR BTOG BTEST BLSR BLSI
JEQ JNE JSLT JULT JSLE JULE
GREV FRINT FILL
JFEQ JFNE JFLT JFNLT JFLE JFNLE
LDX STX
```

比较跳转使用两个源操作数，u32 控制字段是同一函数内的绝对 PC。GREV、FRINT 和 FILL 各有一个源和一个目标，u32 控制字段分别允许 0 到 63、0 到 4 及 2 到 8。FILL 的操作码为 85，要求扩展位 7。浮点比较跳转为 86 至 91，要求扩展位 8。LDX 和 STX 为 92 和 93，要求扩展位 9，使用四个操作数且控制字段为零。LDX 第一个操作数是目标，STX 的四个操作数均为源。

新增操作码只追加到表尾。旧映像无需转换，不认识相应扩展的加载器会拒绝使用它的映像。

## 读取和绑定

0.0.2 限制文件为 64 MiB，每个名称最多 65535 字节，入口签名有至多 1048576 个参数。读取端另外检查 VM 配置中的静态指令、内存和可用扩展限制，拒绝截断、尾随数据和未知标记。读取时仅检验程序和调用窗口，不分配运行时数据内存。

SYS 编号在运行时解析，计费和处理器由宿主注册。装载成功不保证调用符合高级语言类型规则。宿主执行前仍须检查所需的入口 ABI。
