# 工时包B：从lab Buffer迁入正式库

日期：2026-10-23（Asia/Singapore）。需求对应RT-008、NET-03。本任务是待用户独立实现的完整功能块；本文的接口、测试目标和命令不是现有正式源码事实。

## 1. 已核对的起点

正式包 `AegisIO(20261022-164039).zip`：HEAD `9d6c284b5f9c2ac9dba7b8d16030e74ebec840e7`；G2-04收尾补丁9个目标文件与审核稿一致，尚未提交。16个源码/构建/测试文件与前包相同，G2-04成果保留。

lab包 `aegisio-lab(1).zip`：HEAD `93b8ebb85689b392eab64feb62c70c0f3bd72343`；实际Buffer为 `src/buffer.h`、`src/buffer.cpp`，演示为 `src/buffer_demo.cpp`。无lab AGENTS.md。笔记文件名存在Git删除/未跟踪差异，本次未改动；笔记中的历史排期不替代正式项目当前计划。

已实现并可复用：`std::string data_ + std::size_t read_pos_`、可读长度、追加、最多读取count字节、全部读完复位、clear。旧 `read(100)` 在只剩1字节时返回这1字节，是旧接口合同，不是越界错误。旧append接收std::string，传入带显式长度的字符串时已能保存NUL；不能把“缺少pointer/length入口”说成“完全不支持二进制”。

本轮G++13.3.0直接复验：原demo在-O0 -g下通过；补充的显式检查在-O0 -g和-O2 -DNDEBUG下通过空/read(0)/二进制/超量read/复用及交错追加消费。旧demo在-DNDEBUG下虽返回0，但assert已关闭，不作为有效Release正确性证明。环境无CMake/CTest/Ninja。

临时只读观测副本显示：保留1字节未读并循环10000次append("x")、read(1)，可读1，data_.size()为10001，本机capacity为15360；后者只是该标准库实现的实测值。原源码未改。另一个临时实验对部分消费后的对象执行默认移动：目标内容正确，但移出对象readable_bytes为18446744073709551614，暴露游标/字符串状态没有一起复位的问题。

ASan+UBSan两项运行均因LeakSanitizer无法读取/proc任务信息而退出1，未记通过。没有通过关闭泄漏检查来冒充完成；正式版在WSL复验。命令和原始输出见同目录sessions的本轮记录与JSON。

## 2. 为什么需要peek与consume分开

旧read会“复制出数据并立即消费”。读文件或简单实验适用；网络发送必须依据write实际返回的字节数推进，协议解析也可能还没收到完整帧。

例如当前可读HELLO，先read(5)就消费了全部5字节，随后write只接受2字节，则Buffer不再保存LLO，调用者必须额外管理它。正式接口改用：peek取得借用视图，write返回n>0后consume(n)。遇到EAGAIN不消费；解析器只有确认已处理的前缀才消费。此处只是解释后续用法，本任务先完成Buffer单元，不立即改Echo。

read(count)保留为兼容便利接口：复制最多count字节，复制成功后消费同样数量；若复制抛异常，不提前推进游标。可复用旧min和清空逻辑，无须保留逐字符循环作为唯一实现。

## 3. 保留存储表示与建立不变量

继续采用std::string + read_pos_，字符串size就是已存储内容的末端，不必额外保存第二份write_pos。

记S=data_.size()，R=read_pos_，C=data_.capacity()，L=max_bytes_：

| 数量 | 定义 |
| --- | --- |
| 已消费前缀 | [0,R) |
| 当前可读区 | [R,S)，长度S-R |
| 存储长度 | S，含尚未整理的已消费前缀 |
| 字符串容量 | C，至少为S，不等于可读字节数 |
| 不变量 | 0 <= R <= S <= L，并且S <= C |

例如追加abcdef、消费2、再追加XY（暂不整理）：data_为abcdefXY，R=2，S=8，可读cdefXY。整理后存储cdefXY，R=0，S=6，可读内容仍相同。

capacity-size只用于判断字符串是否需要扩容。不能把reserve后的capacity范围直接当作已存在字符，不能未经resize就向size以外写网络数据。本任务通过string.append写入。

L限制未消费字节数，并要求通过整理使存储长度S也不超过L；它不保证std::string.capacity()、分配器开销或进程RSS不超过L。容量增长由标准库管理，不能断言capacity恰好等于请求值或固定翻倍。后续全局动态预算仍按原规划实现。

默认L采用PROJECT_SPEC现有的1 MiB初始参数，可由构造参数配置。L=0允许构造，仅允许空追加；若L超过data_.max_size()，构造抛std::length_error，避免声明无法表示的合同。

## 4. 正式接口骨架（仅声明，方法体由用户完成）

放入正式仓库include/aegisio/buffer.h，沿用项目当前无命名空间的风格；实现放src/buffer.cpp。保留lab文件及其他demo。

```cpp
#ifndef AEGISIO_BUFFER_H
#define AEGISIO_BUFFER_H

#include <cstddef>
#include <string>
#include <string_view>

class Buffer {
public:
    static constexpr std::size_t kDefaultMaxBytes = 1024 * 1024;
    explicit Buffer(std::size_t max_bytes = kDefaultMaxBytes);

    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    Buffer(Buffer&&) = delete;
    Buffer& operator=(Buffer&&) = delete;

    std::size_t readable_bytes() const noexcept;
    std::size_t storage_bytes() const noexcept;
    std::size_t capacity() const noexcept;
    std::size_t max_bytes() const noexcept;
    std::string_view peek() const noexcept;

    [[nodiscard]] bool append(std::string_view bytes);
    [[nodiscard]] bool consume(std::size_t count) noexcept;
    std::string read(std::size_t count);
    void clear() noexcept;

private:
    void compact();
    std::string data_;
    std::size_t read_pos_ = 0;
    std::size_t max_bytes_;
};

#endif
```

storage_bytes/capacity/max_bytes是观察接口，用来核对存储状态和限制，不授予对底层存储的写权限。本阶段Buffer由所属连接直接持有，明确禁复制/移动，避免默认移动破坏移出对象不变量；不影响移动unique_ptr所拥有的连接指针。未来确需Buffer移动时应显式实现并测试双方状态，不能默默恢复默认移动。

## 5. 逐项合同

| 方法 | 行为与失败语义 |
| --- | --- |
| readable_bytes | 返回S-R，不修改对象 |
| storage_bytes/capacity/max_bytes | 分别返回S/C/L |
| peek | 返回整个可读区的string_view，不复制、不消费；空Buffer返回空view |
| append | 接收有效外部字节视图；空追加成功且不修改；超限返回false且对象不变；成功追加所有字节 |
| consume | count<=可读数时精确消费，全部消费则clear；count>可读数返回false且不修改，不静默截断 |
| read | 保留旧合同：复制并消费min(count,可读数)，超量读取不是失败 |
| clear | 清空data_并令R=0，保留配置L；不承诺归还已分配容量 |
| compact | 删除已消费前缀并令R=0，保持可读内容和顺序；不将整理等同释放容量 |

append和read会发生分配，不标noexcept；bad_alloc等分配异常仍可能传播，不把bool误认为捕获了全部异常。append返回false的限额拒绝必须发生在整理/分配/拷贝前；若追加分配在整理后抛异常，要求逻辑可读数据不变、不变量仍成立，不承诺旧view仍可使用。OOM注入与网络回调的异常策略单独记录，不能说本模块已解决全进程OOM恢复。

append输入约定：非空视图必须指向调用期间有效、且不与本Buffer底层字符串重叠的外部数据；不支持直接append(peek())，因为整理/扩容可能使输入失效。需要自追加时先用std::string复制出独立数据，再append。空view走早返回，避免把默认空view的空指针直接交给字符串指针接口。不要构造无效巨长view来“测试溢出”。

借用约定：调用方在任何可能修改Buffer的操作之后重新获取peek；即使指针地址暂时未变，逻辑可读起点也可能已改变。拒绝操作本身保证不修改，但调用方统一重新取view更简单。Buffer销毁后不能保留view；复制std::string_view只复制视图，不延长底层数据寿命。

## 6. 实现顺序与关键分支

先迁入观察/clear/旧read，再实现peek/consume，最后补append/compact/限额。read在获取独立结果后统一使用consume完成推进，避免维护两套不同的消费规则。所有append和consume返回值都要检查。

append的流程由你实现，按下列顺序审查：

1. 计算当前可读数U；用 `bytes.size() > max_bytes_ - U` 判断拒绝，避免先做U+n可能产生的无符号加法溢出。不变量保证减法安全。
2. n=0直接成功；不要整理或访问输入指针。
3. 判断是否需要回收前缀：R>0且（尾部容量不足，或直接追加将使存储长度S超过L）时，compact。
4. 上一步两项判断分别可写成 `n > C-S` 与 `n > L-S`；由不变量保证减法合法。整理后R=0、S=U。
5. 用string.append按指针和显式长度追加，字符串在必要时管理扩容；已有可读数据必须保持。

这套策略既避免每消费一个字节就搬动整个字符串，也避免在已消费前缀可回收时一直扩大历史内容。不要在每次consume里强制erase，也不要在每次追加前shrink_to_fit。

consume的关键是先比较count与可读数，再推进；不合法计数必须在改状态前返回false。count=0成功；全部消费统一clear。read则先min和复制，再consume，两者的超量合同不同。

## 7. 集中验收：一份buffer_test覆盖完整模块

使用显式失败检查，错误信息能定位场景，失败返回非零；不能依赖在Release下消失的assert来判断测试结果。原lab demo的正确案例全部保留在正式测试中。

| 场景 | 要检查的结果 |
| --- | --- |
| 空Buffer、空append、read(0)、consume(0) | 空状态正确，合法空操作成功 |
| 旧abc/read(2)/append(def)/read(3)/read(100) | 依次ab、cde、f，全部读完复位 |
| 二进制 `std::string_view{"A\0B",3}` | 记录3字节；查看不消费；消费1后仍含NUL与B |
| peek重复调用、部分consume | 查看不改变可读数；只消费要求的字节 |
| 超量consume，含SIZE_MAX | 返回false且内容/观察状态不变；绝不先做游标加法 |
| 小限额L=8：追加8字节，再追加1字节 | 恰好上限成功；超限失败且内容、长度和容量不变 |
| 同一限额：消费2后追加2 | 成功；存储长度不超过L；剩余内容与新后缀顺序正确 |
| L=128：追加96个A，消费80，再追加100个B | 可读为16个A加100个B，存储长度116，证明必须回收前缀 |
| 触发实际容量增长 | 依据当前capacity选择合法的更大输入；不假设SSO阈值/固定倍数；验证全部旧内容和新内容 |
| 长时间不完全读空 | L=64，先存1字节，反复追加1再消费1，内容正确且storage_bytes<=64 |
| 全消费后复用、clear后复用、L=0 | 旧状态不残留，0限额只接受空追加 |
| 构造超出string.max_size的限额 | 事先确认max_size<SIZE_MAX后用max_size+1测试length_error，不进行巨大实际分配 |
| 复制/移动策略 | 用type_traits的static_assert验证四种操作均不可用；这是编译期约束，不受NDEBUG影响 |
| view用法 | 修改后重新peek检查内容，不在运行时故意解引用旧view；解释为什么旧view不可继续使用 |

不要为“观察是否失效”执行未定义行为。限额拒绝应先存一份独立内容副本和观察值，操作后重取peek比较；不能拿指向旧内存的view充当期望数据。

## 8. 接入CMake

本轮新增正式文件：include/aegisio/buffer.h、src/buffer.cpp、tests/buffer_test.cpp，并修改现有CMakeLists。现有三个测试和Echo代码保持其已验收行为。

将src/buffer.cpp加入已有add_library(aegisio STATIC ...)列表。新增buffer_test可执行目标，链接aegisio，设置与现有测试一致的-Wall/-Wextra/-Wpedantic；通过add_test注册，并把buffer_test加入现有TIMEOUT 5名单。C++20与include路径由aegisio的PUBLIC属性传播，不再另建重复库。

可参考下面的构建配置形状（路径在你创建文件后才有效）：

```cmake
add_executable(buffer_test tests/buffer_test.cpp)
target_link_libraries(buffer_test PRIVATE aegisio)
target_compile_options(buffer_test PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME buffer_test COMMAND buffer_test)
```

## 9. 用户实现后的运行命令与预期

在正式仓库执行；这些是待执行验收命令，本轮未运行。

```bash
cmake -S . -B build/cmake -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/cmake
ctest --test-dir build/cmake -N
ctest --test-dir build/cmake --output-on-failure

cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
ctest --test-dir build/release -N
ctest --test-dir build/release --output-on-failure
```

预期两种配置都列出并实际运行4项测试，全部通过；零项测试或只看编译成功不算完成。编译失败先处理，不把旧二进制结果当新实现证据。

内存检查单独构建Buffer可执行程序；无需为了本任务临时引入全局CMake sanitizer参数：

```bash
mkdir -p build/buffer-sanitizers
g++ -std=c++20 -O1 -g -Wall -Wextra -Wpedantic \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -Iinclude src/buffer.cpp tests/buffer_test.cpp \
    -o build/buffer-sanitizers/buffer_test &&
./build/buffer-sanitizers/buffer_test
```

预期退出0且无工具报告；这是直接G++运行，不是CMake/CTest sanitizer配置，也不证明其他模块全部通过Sanitizer。若环境本身阻止工具工作，保留完整报错，不能勾通过。本轮助手环境的LeakSanitizer错误必须与WSL结果分别记录。

## 10. 一次提交与个人解释

你可以连续完成整个功能块后，一次提交最新正式源码包、Debug/Release的4项CTest输出、Buffer sanitizer输出。附上三个说明即可：

1. 为什么write只成功n字节就只能consume(n)，以及read与consume的超量规则为何不同？
2. 你的compact什么时候触发，为什么先检查可读限额再整理，以及如何避免长度溢出？
3. peek的借用寿命、复制/移动策略、max_bytes与capacity/RSS分别保证什么？

不要每补一个if就停下等审查；具体卡点可单独问。通过后再把收发状态迁入TcpConnection，并继续Acceptor/TcpServer等既定任务；本任务不降低原计划范围或测试门槛。

## 11. 参考依据

以下为C++工作草案的基础语义参考，示例代码仅使用C++20已有接口；不使用页面可能出现的C++23 resize_and_overwrite等后续接口。

- [string容量与reserve](https://eel.is/c++draft/string.capacity)：size/capacity含义与容量分配。
- [string一般要求](https://eel.is/c++draft/string.require)：修改可能使引用/指针失效、字符串操作异常保证。
- [string_view](https://eel.is/c++draft/string.view.template.general)：视图引用底层范围，其有效性依赖底层存储。
- [string元素访问](https://eel.is/c++draft/string.access)：capacity不能替代size作为字符访问边界。
