# advcc 跨平台回归

tools/test-advcc-targets.py 在 Linux 主机上运行预先构建的程序。默认同时测试 Linux、Wine 下的 Windows x64 程序和通过 adb 连接的 Android arm64 真机。测试脚本需要 Python 3.9 或更高版本，不会启动构建或下载依赖。

## 准备构建

已有相应构建目录时，先确认各个目标程序来自同一版源码。以下命令用于从仓库根目录首次配置，示例选择 MinGW-w64 静态链接和 Android NDK 29。交叉构建时关闭游戏客户端可省去 raylib。

```bash
cmake -S compiler -B build/advcc -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake -S . -B build/win -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DADVCC_HOST_TOOLS="$PWD/build/advcc" -DADVENTURERS_CLIENT=OFF -DCMAKE_SYSTEM_NAME=Windows \
    -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ -DCMAKE_EXE_LINKER_FLAGS=-static
sdk=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-$HOME/Android/Sdk}}
ndk=${ANDROID_NDK_HOME:-$sdk/ndk/29.0.14206865}
cmake -S . -B build/android/arm64-v8a -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DADVCC_HOST_TOOLS="$PWD/build/advcc" -DADVENTURERS_CLIENT=OFF -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 -DANDROID_STL=c++_static

for dir in build/advcc build/win build/android/arm64-v8a; do
    cmake --build "$dir" --parallel 6 --target advcc advar \
        advcc_{source,cpp,diagnostics,ir,simplify,image,backend,promote,inline,runtime}_test \
        advcc_{combine,cfg,scalarize,licm,unroll,memory,ranges,link,object,prune,dispatch,propagate}_test advcc_host advcc_bench
done
```

## 运行

```bash
python3 tools/test-advcc-targets.py
python3 tools/test-advcc-targets.py --skip-android
python3 tools/test-advcc-targets.py --skip-windows --tests cpp runtime
python3 tools/test-advcc-targets.py --tests ts_system --skip-cli
python3 tools/test-advcc-targets.py --host-dir build/advcc --peer-dir build/adv-clang --skip-android --skip-windows --tests
```

- 用 `--host-dir`、`--win-dir`、`--android-dir` 覆盖构建目录。支持从 compiler 单独构建，也会查找根工程的 compiler 子目录。
- `--tests ts_system` 单独验证 TS 前端与宿主 SYS 的缓冲区、调用顺序和错误处理。先在参与对照的构建目录构建 advcc_ts_system_test，默认的 C++ 用例集无需此目标。各平台使用主机构建下相同的 libgc16.a 和 libgc32.a。使用 `--android-only` 时，从 Android 构建目录中 advtsc 旁的 lib 子目录取这两份归档。交叉配置时可用 ADVCC_HOST_TOOLS 指定原生工具供应它们。
- 可选的 `--peer-dir` 指向第二套 Linux 构建。例如用 GCC 和 Clang 各构建一份 advcc，将其中一份设为主机，另一份设为对照。两者会运行相同的测试。如果只构建了 advcc 和 advar，可在命令末尾单写 `--tests`。
- Windows 默认按环境变量 WINE、wine64、wine 的顺序查找。单独解包 Debian 或 Ubuntu 的 Wine 时可传 `--wine-tools DIR`，目录下需有 root/usr/lib/wine/wine64、root/usr/lib/wine/wineserver64、root/usr/lib/x86_64-linux-gnu/wine 和已初始化的 wine 前缀。
- Android 可用 ADB 指定 adb 路径，多台设备时用 ANDROID_SERIAL 选定目标。脚本会固定设备序列号，在 /data/local/tmp 下新建随机目录，推送所选测试、程序和用例，结束时只清理本次创建的目录。请等脚本退出再断开设备。
- 默认运行脚本 TESTS 清单内的独立测试及 CLI 验证。`--tests cpp runtime` 只选两组独立测试，仍会验证 CLI。单写 `--tests` 只验证 CLI，`--skip-cli` 可单独跳过 CLI。缺少所选目标或命令失败时脚本以非零状态退出。

指定 --keep-going 后，某项独立测试失败时会继续执行当前平台上的其他单测和 CLI，最后汇总失败项并返回非零。CLI 内部的编译、交换和重载有文件依赖，某步失败时停止该组。

--device-batch 和 --compare-corpus 也把该选项传给 advcc_corpus。一个程序编译、链接或运行失败后会继续下一个程序，保留出错的文件名、编译位置或出错的优化档。产物编号仍对应原始列表中的序号。只要有失败，该批次就返回非零，调用方不保存部分结果报告。清单格式错误、设备传输失败和进程退出仍会中断批次。TS 和代码生成检查各自在失败时退出。

## 验证范围

使用 CLI 测试时需要 advcc 和 advar。各平台分别编译 lineup，比较 ADVO 和 ADVA 的字节，并与 Linux 双向交换后链接运行。交叉构建传入 ADVCC_HOST_TOOLS 时使用本机工具生成 libnew.a，省略时跳过该库。

每套编译器分别以 -O0、-O1、-O2 编译十四组用例。全部使用 `-nostdinc++` 和同一份脚本头文件。rescue 和 salvo 的入口不接收参数，其余实例传入参数 5。连续调用三次 decide，保留各次调用之间的状态。

| 用例 | 主要覆盖范围 | 三次返回值 |
| --- | --- | --- |
| check | 动态全局初始化、init、数组引用转发、模板、闭包、范围循环、非虚多继承、虚分派、位运算及浮点换算 | -222、-217、-212 |
| library | array、span、模板成员、类型判断、Lambda、非正规数乘法、固定池的普通和数组分配，每次决策后检查空闲容量 | 9、17、25 |
| templates | 模板构造、下标序列、折叠表达式、显式模板 Lambda、optional 和 expected 的错误分支 | 4、1、-1 |
| rotation | 常量求值中的 Lambda、类模板实参推导、可变参数基类、函数引用、tuple 解构、稳定排序及查找 | 2181、4122、3183 |
| selection | 重新公开的静态回调、跨次保留的槽位、负数哨兵与无符号整数安全比较 | -1、43、32 |
| orders | 聚合体中的常量列表、类外嵌套模板、临时对象范围遍历、两组 variant 联合访问与上次选择 | 109、210、407 |
| choices | 重叠字段、常量指针和回调、类外静态成员模板、跨次状态切换 | 13、134、216 |
| proposals | 可写回调表、全局指针、派生 variant 访问、条件表达式中的类转换和可写引用 | 117、336、124 |
| lineup | 五个策略实例、常量回调表、空槽位、按紧急程度和优先级仲裁 | 31、32、11 |
| team | 同一策略的两个对象，由团队入口仲裁 | 10802、10904、21106 |
| callbacks | 模板回调表、非虚多继承的成员函数指针、同一模块的两套内部状态 | 100812、141016、181220 |
| references | 静态引用成员、引用捕获、受约束的占位类型、扁平数组初始化与文件私有状态 | 3215、5218、7221 |
| rescue | 零参数入口、跨模块聚合返回、急救目标排序和有状态的轮换 | 140、0、314 |
| salvo | 跨模块字符串视图、可写数组、只读子区间及带构造函数的返回值 | 107、308、0 |

compiler/tests/targets/callbacks/team.cpp 分别引用 left.cpp 和 right.cpp 中的常量表，检查字符串地址、整数数组切片和尾后地址。两张表各自持有回调，第一套每次执行两次，第二套一次。将三次调用的结果各占两位拼接，可以观察函数编号重定位、接收对象偏移和独立计数器是否都正确。

check 由测试脚本生成，team、lineup、rescue 和 salvo 使用 compiler/examples 下的同名示例，其余源文件在 compiler/tests/targets 下。

compiler/tests/targets/rotation.cpp 在打断蓄力和优先攻击低生命目标两种策略之间轮换。第一次决策时 2 号和 3 号目标评分相同，稳定排序保留 2 号领先。接下来两次都跳过已选中的 2 号，依次选择 4 号与 3 号。返回值为 `槽位编号 × 1000 + 评分 × 10 + 决策次数`。第三次回到打断策略，可以检出决策间误清空冷却记录的问题。

主机编译器重新加载自己的映像。每个对照构建还要执行主机生成的映像，主机也执行对照构建生成的映像。对同一用例、同一优化档逐字节比较 ADVM，并打印 SHA256 便于核对日志。不同优化档只对照约定的输出。

这里的跨平台映像一致性检查只覆盖表中用例。其他有定义行为程序与 GCC、Clang 的差分测试由宿主构建中的 advcc_differential 负责。Wine 覆盖 Windows 二进制及其运行库，原生 Windows 环境仍可单独运行测试程序。

2026-12-28 使用 5bd3e44 的编译器代码，Linux x86-64、MinGW-w64 构建的 Windows x86-64 程序经 Wine、Android arm64 真机各通过 24 项独立检查，14 组用例的 42 份映像逐档相同且可相互加载。另用 e07a15b 的三个安装目录验证四组多文件策略和独立 CMake 宿主。Windows 包经 Wine 从含中文和空格的路径读取 lineup 清单、保存并加载映像，输出 31、32、11，映像与 Linux 一致。

## 复测固定文件

单独指定固定文件时保留该组的语言标准、栈大小和链接选项。重复指定同一文件只执行一次。路径从 compiler/tests/corpus 起算。

~~~bash
python3 -B compiler/tests/differential.py --advcc build/advcc/advcc --cxx g++ --cxx clang++ \
  --check-headers --case cpp23/explicit_object.cpp --case adapters/guides.cpp
~~~

每个原生编译器单独试编显式对象形参的最小声明。没有这种语法的编译器会列出跳过的 cpp23/explicit_* 文件，其他可用编译器照常运行。若所有原生编译器均不支持，普通模式仍比较三档 VM 结果并单独计数，--native-only 则从分母扣除这些文件。一个原生程序也没测到时，--native-only 返回失败。探针通过后，任何实际用例的编译或运行失败都会报告错误。

别名模板实参推导采用独立的 C++20 语法探针。modern/alias_deduction* 在源文件里直接使用该特性。vector/alias_deduction* 和 tree/alias_deduction* 只在脚本头中需要它，因此不支持的编译器仍运行原生标准库版本。测试输出分别标记跳过整个编译器和仅跳过脚本头。

## 比较两份本地编译器

还可以对全部差分程序逐档检查两个宿主构建的 ADVM。给两份编译器指定同一份脚本头，排除安装目录内容不同带来的影响。

```sh
python3 compiler/tests/differential.py --suite all --check-headers \
    --advcc build/advcc/advcc --compare-advcc build/adv-clang/advcc --cxx g++
```

这个检查曾定位到结构体复制时 GCC 和 Clang 对宿主 C++ 函数实参采用不同求值顺序。生成 IR 的调用会改变指令序列，需要显式规定先后。跨编译器比较是回归手段，回放契约仍以同一份 ADVM 为准。

## 在 Android 独立运行

已备好 ARM64 程序时，以下命令只在平板上运行测试。主机提供 Python、adb 和仓库里的测试输入，可以没有本地构建和 Wine。

```bash
python3 -B tools/test-advcc-targets.py --android-only --tests cpp combine
python3 -B tools/test-advcc-targets.py --android-only --tests --skip-cli --device-suites bit ebo
python3 -B tools/test-advcc-targets.py --android-only --tests --skip-cli --device-suites all
```

设备侧 CLI 重新加载本地生成的对象、静态库和映像。语料以一次传输的 tar 包和批处理脚本运行，沿用主机的栈大小与 -lnew 规则。每次编译执行限时 30 秒。三个优化等级的输出逐例比较。这项检查无法发现三个等级共享的错误，仍需用 differential.py 和独立原生编译器交叉验证。保留原命令进行跨平台逐字节比较。

## 把设备结果与原生编译器对照

先在平板逐个验证三个优化级别，全部通过后写出 JSON。桌面随后只运行原生编译器，直接和保存的平板输出比较。

~~~bash
python3 tools/test-advcc-targets.py --android-only --android-dir build/android/arm64-v8a \
  --skip-cli --tests --device-suites chibicc llvm --device-output build/fixtures-arm.json
python3 compiler/tests/differential.py --suite chibicc --suite llvm --check-headers \
  --device-results build/fixtures-arm.json --native-cache build/native-oracles \
  --cxx g++ --cxx clang++ --jobs 1
~~~

设备结果保存实际传输的每个测试源文件的 SHA-256 和三档一致的数值。输出描述该次运行，设备二进制或头文件更新后需重新采样。原生对照可以选同一批中的子集。指定 --device-results 默认只验证固定样例，缺失样例、主源文件内容变化和结果不同均报错。只有设备自差分时不会宣称验证过原生结果。

### 按种子复测表达式

选择 basic 或 all 时，--device-suites 和 --compare-corpus 还可指定 --generated 和 --seed。主机生成有界整数表达式和分支循环，把源码放进同一输入包。Python 直接计算表达式树和每轮变量值。三档输出相同但偏离参考值也会失败。实测可先在平板广泛取样，再选其中一段使用原生编译器复核。

~~~bash
python3 tools/test-advcc-targets.py --android-only --android-dir build/android/arm64-v8a \
  --skip-cli --tests --device-suites basic --device-batch --seed 0xA017 --generated 1024 \
  --corpus-report build/expressions-arm.json
python3 compiler/tests/differential.py --suite basic --seed 0xA017 --generated 16 --ubsan \
  --device-results build/expressions-arm.json --native-cache build/native-oracles \
  --cxx g++ --cxx clang++ --jobs 1
~~~

generated_40983.cpp 对应十进制种子 40983。用 --seed 40983 --generated 1 复测它及 basic 的固定样例。复测时会重新生成该文件，核对源码摘要。生成器、Python 随机序列或源文件变化都可能要求重新采样。

--native-cache 也可用于普通差分或 --native-only。目录只放原生执行结果及依赖记录。键覆盖测试名和源码内容、编译器可执行文件与版本、目标、驱动代码、选项和搜索环境。每次重用均按内容检查 GCC 或 Clang 通过 -MD 列出的头文件，包括系统头文件。更换同版本系统运行库、修改工具链内部文件或改变头文件遮蔽关系后请用新的缓存目录。此机制供受信任的本地测试使用。最终验证可省略 --native-cache 强制重算。

## 批量编译和托管程序

可选测试目标 advcc_corpus 使用与命令行相同的编译、链接、映像和运行时接口。每个测试用例只编译一次，各优化级别分别链接并各建一个新 VM 实例。进程内只缓存不可变的头文件文本和运行库归档。各翻译单元独立预处理，头文件保护、宏及 VM 状态不会跨程序复用。只用于仓库中的可信固定输入。

~~~bash
cmake --build build/android/arm64-v8a --target advcc_corpus advcc advtsc
python3 tools/test-advcc-targets.py --android-only --android-dir build/android/arm64-v8a \
  --skip-cli --tests --device-suites all --device-batch --device-output build/arm-costs.json
python3 tools/test-advcc-targets.py --android-only --android-dir build/android/arm64-v8a \
  --skip-cli --tests --device-ts --device-codegen --device-diagnostics
~~~

--device-diagnostics 在设备上直接运行 advcc --check，复用 compiler/tests/cpp_diagnostics.py 的桌面清单。每组源文件只传输一次，按各自的 REJECT_CASE 宏执行。检查编译器退出码为 1，且标准错误包含预期诊断。批量运行会一次列出所有偏差，并将响应缺项、意外通过和进程异常视为失败。单独运行时可去掉上例的 --device-ts 和 --device-codegen。

--device-codegen 只需要 Android 版 advcc。主机和设备共用 compiler/tests/codegen.py 的输入、期望操作码、静态指令上限和各组参数的结果及费用上限。脚本把所有源程序和脚本头文件一次发到设备，在同一个 shell 会话里编译、反汇编和执行，再把各次运行的标准输出和统计信息分开校验。可单独使用这个选项。

批量模式在 JSON 的 levels 中按 O0、O1、O2 顺序增加四项指标。instructions 是整份映像的静态指令数，max_slots 是所有函数里最大的单个栈帧格数，不等同于运行时最大栈顶。init_cost 和 decision_cost 分别是一次初始化和一次调用实际扣除的 VM 预算。去掉 --device-batch 可用独立 CLI 进程重测。该路径覆盖命令行解析和逐次启动，适合交叉检查批量执行器。

--device-ts 需要同目录的 advtsc、advcc 和 lib 下两份 GC 库。它把同一份托管 .o 分别与 gc16 和 gc32 链接，在三个优化级别保存并重载程序。compiler/tests/ts/cases.py 是 JS 对照与 Android 复测共享的清单，提供输入、预期返回序列、各档栈大小、内存和预算。外部用例按 compiler/tests/ts/corpus 下的原始目录传输，包括 Test262 和 TypeScript 编译器的改编组。设备侧还检查跨调用闭包、回调中收集、环、碎片、预算故障及 65536、65537、70000 格的地址边界。宽地址测试会实际访问 65535 以上的活动对象。TS 与 JS 的语义对照由 compiler/tests/ts/differential.py 单独执行。

设备还运行 compiler/tests/ts/rejected.py 的语法和类型反例，要求退出码为 1 且输出包含对应诊断。进程异常退出和意外接受都算失败。aliasing.ts 的同一映像会在 3072、4096 及各 GC 的大内存配置下复测，紧凑版上限是 65536 格，宽版测试值为 70000 格。独立检查不改变两端公共的 TS 报告。

### 跨平台检查 C++ 语料

各平台另外构建 advcc_corpus。下列命令分别运行共同输入的跨平台检查和仅设备检查。

~~~bash
python3 -B tools/test-advcc-targets.py --tests --skip-cli \
  --compare-corpus llvm_kernels bit ownership --corpus-report build/cpp-targets.json
python3 -B tools/test-advcc-targets.py --tests --skip-cli --android-only \
  --compare-corpus all --corpus-report build/cpp-arm.json
python3 -B compiler/tests/differential.py --suite bit --cxx g++ --cxx clang++ \
  --corpus-results build/cpp-targets.json --jobs 1
~~~

--compare-corpus 接收套件名或 all。只打包一次实际使用的脚本头、源文件、栈大小和分配库，桌面与设备使用相同的相对路径。每个目标只启动一次编译进程。每份源文件写出一个 ADVO 和三档 ADVM，逐文件比较 SHA-256，另核对返回值、静态指令数、最大函数帧、初始化与决策费用。可用 --peer-dir 增加第二份 Linux 构建。差异按源文件和优化档报告，设备只回传摘要和测量值，临时文件统一清理。

报告与 --device-batch 的费用工具兼容，新增 targets、每个用例的 advo 和每档的 advm。--corpus-results 与 --device-results 读取同一格式，旧版未记录目标的结果按 Android 处理。仅在单个目标执行可以验证三档结果并保留快照，不能单独证明平台一致性。只测数值和预算时仍可用 --device-suites 加 --device-batch，省去落盘和计算摘要。

### 跨平台检查托管程序

~~~bash
python3 -B tools/test-advcc-targets.py --tests --skip-cli --ts \
  --host-dir build/advcc --win-dir build/win --android-dir build/android/arm64-v8a
python3 -B tools/test-advcc-targets.py --tests --skip-cli --ts --skip-windows --skip-android \
  --host-dir build/advcc --ts-report build/ts-linux.json
python3 -B tools/test-advcc-targets.py --tests --skip-cli --android-only --device-ts \
  --android-dir build/android/arm64-v8a --ts-report build/ts-arm.json
diff -u build/ts-linux.json build/ts-arm.json
~~~

--ts 使用所选平台的 advtsc。每个程序生成一份 ADVO，按三个优化等级和两种 GC 分别链接 ADVM，重载后执行。除清单的预期结果外，逐项对照对象文件和映像的 SHA-256、静态规模、初始化费用及按调用顺序记录的决策费用。只比较相同优化级别和 GC 布局。主机和 Wine 共用主机构建的运行库，Android 使用对应构建目录的运行库。应从相同源码和宿主工具构建。运行库或编译器不同也可能导致报告有差异。

--ts-report 在通过检查后写入 JSON，可分开运行后对照。设备特有的预算与堆边界压力测试单独报告。retention.ts 在变量离开作用域后核对回收量，仅在 VM 执行。原有 C++ CLI 的映像交叉加载也会核对初始化和每次决策费用。

### 比较两次执行的费用

~~~bash
python3 compiler/bench/corpus_costs.py build/arm-costs.json
python3 compiler/bench/corpus_costs.py build/arm-costs.json --baseline build/arm-before.json --fail-on-regression
python3 compiler/bench/corpus_costs.py build/ts-arm.json --levels 1 2
python3 compiler/bench/corpus_costs.py build/ts-arm.json --baseline build/ts-before.json --fail-on-regression
~~~

C++ 单次调用的报告可用 --device-batch 和 --device-output 或者 --compare-corpus 和 --corpus-report 产生。汇总三档静态指令、各程序最大单函数帧的合计、初始化和决策费用。单函数帧并不等于整条调用链的栈峰值。这些数值描述虚拟机的工作量，解释器的吞吐要另外计时。

默认要求两次样例集合、源码、栈配置、分配库选项、头文件及其余辅助输入一致。摘要取自实际传输的 tar 包，忽略条目顺序和时间戳。--common 只比较源码与配置相同的交集。对比含库升级的整套工具链时可明确指定 --allow-support-changes，此时不能把全部差异归因于优化器。程序结果不同始终会中止比较。--top 控制每个指标列出的回退数，--fail-on-regression 对任意单个样例的开销上升返回非零状态。

TS 报告由 --ts-report 产生。每个程序应有同一份 ADVO 和相同的逐次返回值，六个变体缺一不可。按 gc16 和 gc32 分开统计静态规模、初始化、决策、各程序单轮峰值和含初始化的总费用。--fail-on-regression 会逐轮检查，某一轮变贵即使合计下降也会触发。--levels 只用于观察同一份报告的不同优化等级，此时各档的栈配置可能不同。

TS 输入摘要覆盖实际使用的整棵模块树和两份 GC 库，避免漏记其他测试也会导入的模块。每个测试还单独记录入口源码和链接、执行参数的联合摘要。增加测试也会改变模块树，可用 --common --allow-support-changes 比较入口及参数未变的部分。旧报告缺少输入摘要，必须显式允许辅助输入变化，且要求配对的 ADVO 摘要一致，调用参数需另行核对。

## 本地 GCC 上游用例

compiler/tests/gcc_cases.py 读取一个可信的 GCC 源码目录。使用 gcc-mirror/gcc 的 releases/gcc-14.2.0 版本，根目录应包含 gcc/testsuite/g++.dg。只需清单所列文件，保持原始 LF 行尾。--manifest 按 sha256sum 格式列出来源路径和摘要，包含单独探针。脚本在编译前逐份核对 SHA-256，不会下载、改写或将 GCC 源码加入仓库。可用 --case torture/pr71792.C 之类的选项限定单个输入。

~~~bash
python3 -B compiler/tests/gcc_cases.py --manifest | (cd /path/to/gcc && sha256sum -c -)
python3 -B compiler/tests/gcc_cases.py --gcc-source /path/to/gcc \
  --advcc build/compiler/advcc --cxx g++ --cxx clang++
python3 -B compiler/tests/gcc_cases.py --gcc-source /path/to/gcc \
  --android-dir build/android/arm64-v8a
~~~

原生端运行原样的 C++17 程序并检查进程返回值。advcc 端在临时目录生成输入，把断言失败改为 VM 故障，去掉 GCC 优化提示。两个内存操作样例使用脚本库的 cstring。pr59163.C 只涉及 6 至 9 乘 6 的精确运算，改用 binary64。decomp1.C 和 decomp7.C 中的 signed char 和 float 改为脚本整型和 binary64，数值均可精确表示，不比较对象大小或字节偏移。eval-order5.C 和 lambda-this2.C 将 C 链接的 abort 声明替换为失败宏。其余涉及异常、C 变参、GNU 省略条件中项或汇编等的用例只验证原生执行。

opt 组在 VM 端把 C 链接的 abort 换成失败宏，fold2.C 唯一的 exit(0) 在 main 末尾，改为返回 0。call3.C、inline9.C、nrv4.C 和 enum1.C 使用能精确保存测试数据的脚本整型替代 short 与 unsigned char，保留数值和控制流断言，不测宿主窄整数 ABI。vrp2.C 将 GNU 的 __null 换为 nullptr。nrv2.C 要求具名返回值优化，属于 C++17 的可选行为，只验证原生结果。nrv6.C 在两端都验证提前返回时构造与析构配对。

默认检查 71 份源码，其中 64 份同时适用于 VM。另有一份 `--case cpp1z/elide2.C` 单独检查聚合中右值引用绑定的临时量寿命。相同的发行版原文用 GCC 13.3 通过，用 Clang 18.1 触发其断言。显式选择时保留断言失败的退出状态。

Android 选项会把适配后的适用样例、脚本头及设备版库临时传到当前选中的设备，退出时删除该次传输的目录。三种模式可单独运行或合用。

另有一组只编译的 C++17 上游用例。compiler/tests/gcc_compile.py 读取同一发行版目录，83 份输入原样复制到临时目录，按自己的清单校验，不添加入口、不链接、不运行。这里的 cpp1z/fold2.C 含有不可执行的表达式，与运行组的 opt/fold2.C 不同。59 个正例要求宿主语法检查成功，advcc 还须生成非空对象。24 个反例要求编译器以状态 1 退出并核对首条错误的源文件和行号，advcc 还核对原因。GCC、Clang 有时分别指向跳转和目的标签，允许的位置逐例列出。只核对这一条诊断，未执行 DejaGNU 中的警告、汇编匹配、目标平台条件等指令。

~~~bash
python3 -B compiler/tests/gcc_compile.py --manifest | (cd /path/to/gcc && sha256sum -c -)
python3 -B compiler/tests/gcc_compile.py --gcc-source /path/to/gcc \
  --advcc build/compiler/advcc --cxx g++ --cxx clang++
python3 -B compiler/tests/gcc_compile.py --gcc-source /path/to/gcc \
  --android-dir build/android/arm64-v8a
~~~

可以用 --case cpp1z/constexpr-lambda8.C 单独复查。编译器崩溃、超时、无关的更早报错、摘要不符、设备结果错序或丢失均视为失败。advcc_gcc_compile_runner 在 CTest 中离线检查这些判定，不要求外部源码。
