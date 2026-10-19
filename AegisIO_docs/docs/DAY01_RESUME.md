# 今晚继续：DAY01-RESUME

> 历史课件：DAY01第一课。当前G2-04收尾状态见[CURRENT_TASK](CURRENT_TASK.md)，不要照本文的“今晚/当前”重新初始化、安装或重做已验收基础。以下原课件保留，按具体知识缺口查阅。

目标：沿用已有成果，补完源代码、编译、链接、CMake、GDB 与 Git 的第一课。预计最多 3～4 小时，做不完保留停点。学习文件始终放在 `~/aegisio-lab`。

## 1. 先定位，不重来

先让本地 Codex 只读检查。你自己查看也可以，在 WSL Ubuntu 中运行：

```bash
pwd
ls -la ~/aegisio-lab
ls -la ~/project/AegisIO
git -C ~/aegisio-lab status --short
git -C ~/project/AegisIO status --short
```

目录中的相关源码和配置也要打开阅读。`git status` 报“不是 Git 仓库”只说明需要核对该目录是否初始化；不要因此删除或重建目录。已有源码优先保留。

工具仅在没有近期成功证据时检查：

```bash
g++ --version
cmake --version
ninja --version
gdb --version
git --version
uname -a
```

WSL 版本需要在 **Windows PowerShell** 看 `wsl -l -v`；Ubuntu 的 `uname -a` 不能完整替代发行版是否 WSL 2 的确认。确认后记录一次即可。缺哪个工具再安装哪个，不重复整套安装。若没有 WSL 或工具，先解决实际缺项，再执行本课。

| 检查结果 | 今晚从哪里开始 |
| --- | --- |
| hello.cpp 还没有 | 第 2 步 |
| 已有源码但没有手动构建证据 | 第 3 步 |
| 手动构建成功但 CMake 未通过 | 第 4 步 |
| 两种构建都成功，没调试过 | 第 5 步 |
| 调试也已做过 | 检查第 6～8 步，缺什么补什么 |

## 2. 核对 Hello 程序

已有 `src/hello.cpp` 时先看它，不覆盖。若内容不同但实现同等目标，可以沿用并调整断点和变量名；确实没有文件再创建以下示例：

```cpp
#include <iostream>

int add(int a, int b)
{
    return a + b;
}

int main()
{
    const int left = 20;
    const int right = 22;
    const int result = add(left, right);
    std::cout << result << '\n';
    return 0;
}
```

`#include` 引入声明；`add` 是接收两个整数、返回整数的函数；`left/right` 是 main 的局部变量；调用时它们的值传给形参 a/b。`const` 表示这些整数初始化后不能再赋新值。`std::cout` 输出结果，`'\n'` 表示换行。

对这个普通程序，把 main 理解为自己编写的程序逻辑入口即可；运行库初始化等底层启动细节以后再学。`return 0` 把成功状态返回给调用环境。

练习：先口算输出；再把两个实参改为其他小整数，预测结果后运行。不要测试会导致 int 溢出的输入。

## 3. 手动编译与链接

在 Ubuntu 中逐条运行：

```bash
cd ~/aegisio-lab
mkdir -p build/manual
g++ -std=c++20 -Wall -Wextra -Wpedantic -g -O0 -c src/hello.cpp -o build/manual/hello.o
g++ build/manual/hello.o -o build/manual/hello
./build/manual/hello
```

示例原值应输出 42。第一条 g++ 命令以 `.o` 结束；`-c` 表示不进行最终链接。广义的“编译”步骤还包含预处理、编译为汇编、汇编等阶段，目前先掌握它产生目标文件。第二条 g++ 把目标文件与所需库链接成可执行程序。

| 选项 | 含义 |
| --- | --- |
| `-std=c++20` | 选择 C++20 标准模式 |
| `-Wall -Wextra -Wpedantic` | 开启常用及额外的标准相关警告，不代表检查所有问题 |
| `-g` | 生成调试信息 |
| `-O0` | 关闭优化，便于初次跟踪源码 |
| `-c` | 生成目标文件，不进行最终链接 |
| `-o 路径` | 指定输出位置 |

`./build/manual/hello` 是相对当前目录的路径。Shell 遇到不含 `/` 的命令通常按 PATH 查找；这里用路径明确告诉它执行哪个程序。对于 `build/manual/hello` 这样本身包含 `/` 的写法，开头的 `./` 并非必需；它只是把“当前目录起算”写得更清楚。

## 4. CMake 构建

已有 `CMakeLists.txt` 时，让 Codex 先解释已有配置，确认目标和生成目录；不要直接替换。若不存在，第一课的最小配置可以是：

```cmake
cmake_minimum_required(VERSION 3.20)
project(aegisio_lab LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(hello src/hello.cpp)
target_compile_options(hello PRIVATE -Wall -Wextra -Wpedantic)
```

这是面向 Linux GCC/Clang 的示例。若本机 CMake 低于此示例最低版本，先核对工具环境再决定升级或合理调整，不通过盲改版本行掩盖不支持的功能。

对应上面的配置执行：

```bash
cmake -S . -B build/day01-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/day01-debug
./build/day01-debug/hello
```

若已有同等 Debug 构建目录，直接复用实际路径；只有旧目录的生成器冲突等情况才使用新目录，避免无理由删除旧构建。`-S` 指源码目录，`-B` 指生成文件目录，CMake 描述目标并生成构建规则，Ninja 按规则调用编译器。不要把 CMake 当成 C++ 编译器。

观察：只改 hello.cpp 后重新构建；再不改任何文件重新构建。两次输出有何差别？

## 5. GDB：按执行位置观察

下面顺序对应上述原始示例。使用你实际的 Debug 可执行文件路径：

```bash
gdb ./build/day01-debug/hello
```

进入 GDB 后：

```gdb
break main
run
next
next
print left
print right
break add
continue
print a
print b
bt
finish
next
print result
continue
quit
```

操作时要看 GDB 当前停在哪一行：停在变量定义前，它还未完成初始化；下一行是准备执行的语句，不能把“已经显示”当成“已经执行”。不同编译器的行映射可能稍有差异，必要时用 `list` 或 `next` 调整。

这里从 main 使用 **continue** 跑到 add，没有重新 run。若重新 run 而保留 main 的断点，会再次停在 main，此时 a/b 不在当前作用域；不能照旧直接 print a/b。

`next` 执行一行而不进入普通函数内部；`continue` 到下个断点；`finish` 运行到当前函数返回；`bt` 查看调用栈。函数返回后赋值语句是否完全执行也要看当前位置，因此在查看 result 前观察并适当 next。

练习：用自己的话描述 `main → add → main`；说明为什么 main 看得到 left，而 add 看到的是 a。记录一段简短调试结果，不需要把整屏输出全部截图。

## 6. 一次真实排错

只对自己的 Hello 练习操作：临时删掉 `const int left = 20;` 末尾分号，重新构建。找到第一条与源码相关的错误，确认文件、行号和原因，再恢复分号重新构建运行。

错误位置可能报在后面一行，因为编译器到那里才发现无法继续解析。失败后旧的可执行文件可能仍在，不能运行旧文件看到 42 就说这次修改编译通过。

可选的链接错误练习留给 D02：只有函数声明却不提供定义，观察“编译成功、链接失败”的区别。今晚时间不够不用追加。

## 7. 分仓库保存

在学习仓库维护 `.gitignore`，已有内容保留并检查是否忽略 `build/`。写一份 `notes/day01.md`：本次命令、一个错误、对编译/链接的解释、没懂的问题。

确认相关文件确实存在后，在学习仓库执行：

```bash
cd ~/aegisio-lab
git status
git diff
git add src/hello.cpp CMakeLists.txt .gitignore notes/day01.md
git diff --cached
git commit -m "learn: verify day01 build and debugging"
git log -1 --oneline
```

若没有新改动，不必为了形式重复提交。若身份未配置，在当前仓库设置你自己的名字与邮箱再提交；不需要把邮箱发到对话中。若不是 Git 仓库且确定这里就是自己的学习目录，再初始化；已有仓库不重复建立历史。

正式项目中的文档修改回到 `~/project/AegisIO` 单独保存；由用户或获得提交授权的 Codex 检查 diff 后提交。这两个路径的提交互不替代。

## 8. 验收问题与结束记录

请不看答案，用自己的话回答：

1. `.cpp`、`.o`、可执行文件分别是什么？编译和链接各解决什么？
2. 为什么生成 `.o` 后还不能把它当最终程序运行？
3. `-g` 和 `-O0` 为什么适合今天调试？
4. `const int` 的限制是什么？a/b 与 left/right 有什么关系？
5. CMake、Ninja、g++ 各自做什么？
6. `-S .`、`-B build/day01-debug` 指向什么？
7. 为什么不提交 build？构建失败后为什么不能凭旧程序输出判断成功？
8. GDB 的 next、continue、finish 有什么区别？

代码验收：两个构建路径、一次断点观察、一次错误修复、可靠保存。

理解验收：能独立解释上述主要问题；不会的标记为待补，继续问网页版。把命令结果摘要、相关代码、自己不懂的准确点发给网页版，比只说“运行成功了”更有用。

最后更新 `STATUS.md` 和 `CURRENT_TASK.md`。今晚通过就进入 D02；没有通过就写明“下次从第几步继续”，不重新从安装开始。
