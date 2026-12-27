# advcc 命令行和宿主接口

按 [独立构建说明](advcc.md) 编译工具。下面命令从仓库根目录运行，假设脚本保存在 build/advcc/example.cpp。

```cpp
int counter = 10;
void init() { counter += 2; }
int decide(int step) { counter += step; return counter; }
```

```sh
build/advcc/advcc -O2 --run --arg 3 --repeat 3 --stats build/advcc/example.cpp
build/advcc/advcc -O2 -o build/advcc/example.advm build/advcc/example.cpp
build/advcc/advcc -S build/advcc/example.advm
build/advcc/advcc --run --arg 3 build/advcc/example.advm
```

第一条命令依次输出 15、18、21。最后一条创建新实例，重新初始化后输出 15。进程成功返回 0，脚本每次成功返回的非 void 值单独占一行。统计和诊断写入标准错误。

## 选项

| 用途 | 参数 |
|---|---|
| 选择入口 | 编译默认选择 decide，再尝试 main。用 `--entry NAME` 指定其他函数，保存的映像已有固定入口 |
| 选择动作 | `--check`（默认）只编译或装载并校验。也可任选 `-E` 查看预处理记号、`--emit-ir` 查看 SSA、`-S` 反汇编、`--run` 运行 |
| 编译 | `-O0`、`-O1`（默认）、`-O2`。用 `-I DIR` 或 `-IDIR` 逐个添加头文件搜索路径 |
| 二进制输出 | `-o FILE.advm` 只写 [程序映像](advcc-image.md)，可与 `--run` 一起使用。拒绝写入当前源码、已读取的头文件、符号链接或已有的非映像文件 |
| 传参 | 每个 `--arg VALUE` 传递一个入口参数，按声明顺序排列。整数支持十进制和 0x 前缀。指针是 VM 单元地址，可传 nullptr |
| 持久化状态 | `--repeat N` 用同一组参数重复运行 N 次，复用状态，每次获得新预算 |
| 资源 | `--budget N` 设每次决策的预算，`--init-budget N` 单独设置初始化预算，省略时沿用决策额度。`--words N` 设数据内存单元数，`--max-instructions N` 设程序静态指令上限 |
| 统计 | `--stats` 报告各次优化前后的 IR 计数、映像大小、初始化及每次决策消耗的预算 |

命令行的头文件解析器读取本地文件。双引号包含先查询当前文件的目录。随后按顺序搜索用户提供的目录、可定位的工具旁 stdlib 和安装目录中的 share/advcc/include、构建时配置的标准库目录。服务端处理外部提交的源码时，可通过 CompileOptions.include 自行提供只访问已授权源文件的解析器。

## 嵌入宿主

compiler/include/advcc/runtime.hpp 中的 Instance 保存一份程序的状态。

1. 通过 buildImage 生成映像或用 readImage 读取二进制。按 SYS 编号提供 Binding，每项含名称、参数和结果类型、稳定查询承诺及带费用的回调。运行时检查这些信息和调用帧大小。独立命令行没有绑定任何 SYS。
2. 构造 Instance，调用 initialize()，即使没有动态初始化也要调用。传入单独的预算时只影响首次初始化。重复调用返回缓存的结果。初始化失败后该实例无法继续执行脚本。
3. 逐次调用 run，传入与入口签名一致的单元序列。成功时通过 result() 获取原始位模式。void 或决策失败时没有结果。某次决策失败不会自动回滚先前写入，也不会阻止下一次决策。
4. 宿主可用 memory() 观察只读内存，用 phase() 区分初始化、决策和空闲。回调不能重入同一个实例。实例供单线程调用，回调可以按阶段拒绝不合法的操作。
