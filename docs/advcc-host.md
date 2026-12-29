# 把有状态的策略嵌入 C++ 宿主

compiler/examples/host.cpp 实现了 docs/cpp-script.md 开头的验收场景。脚本和模拟头文件都嵌在示例中，可以独立于游戏运行。示例只验证编译器和虚拟机的接入方式，正式游戏 API 仍未定稿。

## 运行

在仓库根目录使用 CMake 和支持 C++23 的编译器构建。

~~~sh
cmake -S compiler -B build/advcc -DCMAKE_BUILD_TYPE=Release
cmake --build build/advcc --config Release --target advcc_host
./build/advcc/advcc_host
~~~

使用 Visual Studio 多配置生成器时，运行 build/advcc/Release/advcc_host.exe。加上 `--check` 可以静默自检。两种模式都会按 O0、O1、O2 各跑一次，遇到不符合预期的行为会返回非零退出码。

## 从输出看实例状态

每行的 A、B 代表从同一份 ADVM 映像创建的两个独立实例。方括号记录脚本中 Tracker 的状态。构造函数把 last 和 changes 设为 −1 和 0，随后 init 观察开局目标。

| 实例 | 阶段 | 查询结果 | last | changes | 行动 |
|---|---|---:|---:|---:|---|
| A | 初始化 | 3 | 3 | 1 | |
| A | 决策 1 | 3 | 3 | 1 | 攻击 3 |
| A | 决策 2 | 5 | 5 | 2 | 攻击 5 |
| B | 初始化 | 0 | 0 | 1 | |
| B | 决策 1 | 0 | 0 | 1 | 攻击 0 |
| A | 决策 3 | −1 | 5 | 2 | 等待 |
| B | 决策 2 | 7 | 7 | 2 | 攻击 7 |

B 开始运行后，A 仍然记得上一次攻击的目标 5。B 用目标 0 验证了零号目标也能被选中。各优化级别都校验调用顺序、参数、脚本状态和返回行动。输出中的指令数表示映像里静态保存的指令总数，不能据此推算一次决策的费用。

## 接入时要注意的约定

- **编译脚本时**，makeImage 通过 CompileOptions.include 只提供 test_sdk，SDK 包装函数直接调用 __builtin_sys。编译完成后，示例用内存流写出 ADVM，再读回并检查入口签名。只负责执行的进程可以直接加载已有映像。
- **绑定系统调用时**，Team::bindings 按编号注册只读计费和共享缓冲区执行回调，宿主负责检查长度。脚本的 int 是 64 位有符号整数，VM 用无符号 Word 搬运位模式。示例用一个单元返回 Action，非负值代表攻击目标编号，−1 代表等待。宿主拿到行动后仍需按实际规则验证。
- **每份持久策略需要一个独立的 Instance**。先调用 initialize，之后每次更新目标快照并调用 run。重复 initialize 不会重跑构造函数。测试钩子 inspect 允许宿主核对字段，避免依赖编译器分配的全局地址。回调捕获的宿主对象需要活到实例停止使用这些回调为止。
- **宿主负责检查调用阶段**。first_enemy 只允许在初始化阶段调用，weakest_enemy、wait、attack 只允许在决策阶段调用。回调拒绝请求会触发系统调用故障。初始化或决策故障后实例永久失效。决策失败时不要读取旧结果。checkPhases 用两条故意越过阶段边界的脚本验证这些限制。
手写和 SDK 封装的 SYS 一律按有副作用处理。

## 在独立 CMake 工程中使用内存链接器

compiler/examples/embedded 是可单独复制的最小宿主工程。它在内存中编译一份策略和一个团队入口，用两个模板特化分别维护计数。链接完成后，源码与中间对象都先销毁，调用者只保留最终映像。三次决策输出 11、22、33。两位数的每一位分别来自一个实例的计数器。

在仓库根目录执行以下命令。安装目录包含完整示例。可以移动整个目录，重新配置宿主时传入新的安装前缀。

```sh
cmake -S compiler -B build/advcc -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/advcc --target advcc
cmake --install build/advcc --prefix "$PWD/build/advcc-sdk" --component advcc
cmake -S build/advcc-sdk/share/advcc/examples/embedded -B build/advcc-embedded -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$PWD/build/advcc-sdk"
cmake --build build/advcc-embedded
ctest --test-dir build/advcc-embedded --output-on-failure
```

外部工程用 `find_package(advcc CONFIG REQUIRED)` 和 `target_link_libraries(strategy PRIVATE advcc::cpp advcc::runtime)`。包还导出 advcc::source、advcc::ir、advcc::vm 和可执行目标 advcc::advcc、advcc::advar。库使用 C++23，宿主和安装包应使用兼容的工具链、目标架构与运行库。交叉编译时用目标平台的包链接宿主，如需在构建机上执行编译器，请另建本机版本。

C++ 接口在 include/advcc。脚本头文件放在 share/advcc/include，宿主可通过 CompileOptions.include 提供给脚本，不要将它们加入本机 C++ 的头文件搜索路径。重新配置或移动安装包时，不需要改变脚本中的头文件名。

### 在宿主中编译 TS 策略

只安装 advcc 时，C++ 宿主沿用上面的命令。需要 TS 前端时，在同一个前缀补装 advtsc 组件，再配置外部工程。

```sh
cmake --build build/advcc --target advtsc
cmake --install build/advcc --prefix "$PWD/build/advcc-sdk" --component advtsc
cmake -S build/advcc-sdk/share/advcc/examples/embedded -B build/advcc-embedded -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$PWD/build/advcc-sdk"
cmake --build build/advcc-embedded
ctest --test-dir build/advcc-embedded --output-on-failure
```

在需要 TS 的工程里用 `find_package(advcc CONFIG REQUIRED COMPONENTS ts)` 和 `target_link_libraries(managed PRIVATE advcc::ts advcc::runtime)`。同时支持两种安装的工程可用 `OPTIONAL_COMPONENTS ts`，再用 `if(advcc_ts_FOUND)` 检测。advcc::advtsc 是命令行工具目标。仅使用 TS 命令行时可以单独安装 advtsc。

compiler/examples/embedded/managed.cpp 将内存中的 TS 源码交给 advcc::ts::compileObject，从 share/advcc/lib 读入 libgc16.a 或 libgc32.a，再通过公共链接器与运行时执行。脚本的 number 返回值按 binary64 位模式读取。两套库分别验证对象在三次决策间保存的状态。带 import 的程序需用 CompileOptions.include 提供依赖源码。宿主可以同时使用两种前端，用户的 TS 和 C++ 程序分别链接。

## 从安装目录运行团队脚本

安装包的 share/advcc/examples 中有 team、lineup、rescue、salvo 四份内存链接示例和 embedded 宿主。示例引用同目录中的头文件，移动目录后仍然有效。运行自带示例可以先把当前工作目录切换到安装前缀。以 Windows PowerShell 为例，以下命令会将映像写入用户临时目录。

```powershell
$image = Join-Path $env:TEMP "lineup.advm"
.\bin\advcc.exe -O2 -o $image .\share\advcc\examples\lineup\arbiter.cpp .\share\advcc\examples\lineup\policy.cpp
if ($LASTEXITCODE -ne 0) { throw "策略编译失败" }
.\bin\advcc.exe --run --arg 5 --repeat 3 $image
```

输出依次为 31、32 和 11。参数 5 表示只有第一个和第三个槽位可用。使用同一映像启动另一个进程会创建新的运行实例。
