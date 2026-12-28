# advcc 命令行和宿主接口

按 docs/advcc.md 编译工具。下面命令从仓库根目录运行，假设脚本保存在 build/advcc/example.cpp。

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

组合多个翻译单元时，先列 .cpp 和 .o，最后列出静态库。示例见 docs/advcc-modules.md。

## 选项

| 用途 | 参数 |
|---|---|
| 选择入口 | 编译默认选择 decide，再尝试 main。用 `--entry NAME` 指定其他函数，保存的映像已有固定入口 |
| 选择动作 | `--check`（默认）只编译或装载并校验。也可任选 `-E` 查看预处理记号、`--emit-ir` 查看 SSA、`-S` 反汇编、`--run` 运行 |
| 编译 | `-O0`、`-O1`（默认）、`-O2`。用 `-I DIR` 或 `-IDIR` 逐个添加头文件搜索路径 |
| 分离编译 | `-c` 生成可重定位的 .o，可选 `-o FILE.o`。对象保留 IR，优化档在最终链接时生效 |
| 静态库 | `advar rcs libNAME.a file.o` 归档，`-L DIR -lNAME` 查找，`-nostdlib` 禁用默认库目录。普通动态分配使用 `-lnew` 或提供自定义运算符 |
| 预处理 | `-DNAME[=VALUE]` 定义对象宏，`-UNAME` 取消定义。`-nostdinc++` 或 `-nostdinc` 禁用默认脚本库，仍搜索显式给出的目录 |
| 二进制输出 | `-o FILE.advm` 写入程序映像，格式见 docs/advcc-image.md。可与 `--run` 一起使用。拒绝写入当前源码、已读取的头文件、符号链接或已有的非映像文件 |
| 传参 | 每个 `--arg VALUE` 传递一个入口参数，按声明顺序排列。整数支持十进制和 0x 前缀。指针是 VM 单元地址，可传 nullptr |
| 持久化状态 | `--repeat N` 用同一组参数重复运行 N 次，复用状态，每次获得新预算 |
| 资源 | `--budget N` 设每次决策的预算，`--init-budget N` 单独设置初始化预算，省略时沿用决策额度。`--words N` 设数据内存单元数，`--max-instructions N` 设程序静态指令上限 |
| 统计 | `--stats` 报告各次优化前后的 IR 计数、映像大小、初始化及每次决策消耗的预算 |

## 源码警告

```sh
build/advcc/advcc -Wall -Werror --check compiler/examples/team/arbiter.cpp compiler/examples/team/policy.cpp compiler/examples/team/board.cpp
```

默认报告显式声明的弃用接口、被丢弃的 `[[nodiscard]]` 结果和无法识别的属性。`-Wall` 另检查未使用的具名形参、普通局部变量和意外贯穿。`-Werror` 让启用的警告导致命令失败，跳过输出映像与执行。`-w` 关闭全部警告，语法和类型错误照常报告。警告仅在源码编译时产生，包含文件名、行、字节列、文字说明和类别。

```cpp
[[nodiscard("check the score")]] int score(int v) { return v * 2; }
int decide([[maybe_unused]] int tick) {
    int points = 3;
    switch (points) {
    case 3:
        ++points;
        [[fallthrough]];
    default:
        return score(points);
    }
}
```

- 函数声明前可写 `[[nodiscard]]` 或 `[[deprecated("reason")]]`，类与枚举放在 `struct`、`class`、`enum` 或 `enum class` 后。直接调用使用选中的重载信息，按值返回的类型也能要求调用者消费结果。用 `(void)score(points)` 明确丢弃。间接调用的函数指针签名不带原函数的属性。
- `[[maybe_unused]]` 放在参数或变量声明前。检查基于当前实例化的主体，跳过未展开的模板、结构化绑定和可能有生命周期作用的类局部对象。它不分析写入的值最终有没有人读取。
- `[[fallthrough]];` 写在同一分支末尾，后接 `case` 或 `default`。连续空标签和两臂均返回的分支不会触发贯穿警告。
- 嵌入式调用可设置 `CompileOptions::onWarning` 接收 `Warning`，通过 `extraWarnings` 开启附加检查。没有回调时保持静默。每个翻译单元按位置和类别去重。宿主自行决定是否接受带警告的结果。常量求值内部、未实例化模板和构造函数属性尚未完全覆盖。

## 预处理

宏选项按命令行顺序生效。`-DDEBUG` 等价于 `-DDEBUG=1`，`-DDEBUG=` 定义空替换列表。后面的 `-D` 可以覆盖前面的定义，`-U` 可以取消尚未定义的名字。也可写成 `-D DEBUG=1` 和 `-U DEBUG`。替换内容限单行，含空格时将整个参数加引号。函数宏仍写在源码或头文件中。

~~~sh
advcc -DFEATURE -DSTEP=3 -UDEBUG -E example.cpp
advcc -DFEATURE -DSTEP=3 -UDEBUG --run --arg 3 example.cpp
advcc -nostdinc++ -I compiler/stdlib -DADVCC_HEAP_CELLS=128 --check example.cpp
~~~

`-E` 和编译使用同一套宏定义及头文件查找规则。命令行宏在单独的 `<command line>` 源中处理，主文件的行列、文件名和相对包含基准保持不变。命令行宏与源码共用预处理预算。宏、头文件路径和禁用默认脚本库的选项只适用于源码输入。

双引号包含先搜索发出包含指令的文件所在目录。接着按命令行顺序搜索各个 `-I` 目录，最后查询默认脚本库。尖括号包含从 `-I` 开始。禁用默认脚本库仍可读取本地文件。服务端可通过 CompileOptions.include 提供只访问已授权源文件的解析器，使用 CompileOptions.preamble 向主文件之前插入独立的预处理输入。

## 安装和迁移

用 CMake 的安装前缀指定工具目录。完整复制或移动安装目录时，保留 bin 与 share/advcc/include 的相对位置。将新目录下的 bin 加入 PATH 后，可以在其他工作目录直接运行 advcc。

~~~sh
cmake --install build/advcc --prefix "$HOME/advcc"
export PATH="$HOME/advcc/bin:$PATH"
advcc --help
~~~

Windows PowerShell 下可按下面的方式安装。多配置生成器的 `--config` 应与先前构建的配置一致。

~~~powershell
cmake --install build/advcc --config Release --prefix "$HOME/advcc"
$env:Path = "$HOME/advcc/bin;$env:Path"
advcc --help
~~~

Linux 和 Windows 通过实际运行的可执行文件定位默认脚本库。优先使用安装目录中的 share/advcc/include，其次使用可执行文件旁的 stdlib。两者均不存在时，开发构建可回退到构建时指定的源码库目录。默认库只选一个根目录，避免混用不同版本的头文件。

## 嵌入宿主

生成映像时用 `--stack-words N` 声明固定栈容量，N 为正整数，单位为 64 位单元。默认最多使用 512 个单元。包含大局部数组或深递归时可显式增大，例如 `advcc --stack-words 2048 --run main.cpp`。已有映像的栈字段为零时使用运行时的默认值，非零时保留声明值。

compiler/include/advcc/runtime.hpp 中的 Instance 保存一份程序的状态。

1. 通过 buildImage 生成映像或用 readImage 读取二进制。按 SYS 编号提供 Binding，每项提供 cost 和 invoke，空项表示未注册。独立命令行没有绑定任何 SYS。
2. 构造 Instance，调用 initialize()，即使没有动态初始化也要调用。传入单独的预算时只影响首次初始化。重复调用返回缓存的结果。初始化失败后该实例无法继续执行脚本。
3. 逐次调用 run，传入与入口签名一致的单元序列。成功时通过 result() 获取原始位模式。void 或决策失败时没有结果。某次决策失败不会自动回滚先前写入，实例永久失效，后续调用返回首次故障。
4. 宿主可用 memory() 观察只读内存，用 phase() 区分初始化、决策和空闲。回调不能重入同一个实例。实例供单线程调用，回调可以按阶段拒绝不合法的操作。
