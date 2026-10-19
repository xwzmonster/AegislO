# 当前进度：事实入口

核验日期：2026-10-15（Asia/Singapore）。当前依据是上传快照 `AegisIO(20261015-142758).zip`，HEAD `be16a9a726ce0dcf02c6c94c4168b9a7950c9c24`。**未直接连接或验证用户WSL实时工作区。** 排期只见 [ROADMAP](ROADMAP.md)，不据排期宣布完成。

## 1. 当前结论

- 已有UniqueFd、I/O辅助函数、EPollPoller、Channel、EventLoop和EventLoop驱动的多连接Echo。
- G2-04采用两阶段分发、受限defer_after_batch和批次末清理，已有实现；现有回归通过。
- **当前任务仍为G2-04收尾验收：个人理解与最终收尾待完成。** 不将代码通过自动当作理解通过。
- 正式Buffer/Acceptor/TcpConnection/TcpServer、通用跨线程任务/eventfd、TimerQueue、ObserveKV、可观测性/背压/预算、远程CI和Benchmark尚未实现；v1.0—v3.0尚未开始正式功能实现。
- G2-04不是整个G2：后续连接模块、通用任务和Timer仍缺。已有Phase 1/2和G2-01—03正确成果保留，不重新开始。

## 2. 证据来源与适用范围

| 证据ID | 来源/本次做了什么 | 结果 | 不能推导的结论 |
| --- | --- | --- | --- |
| E-SNAPSHOT | 本次新上传与上一轮083203压缩包逐文件比较；读取Git/文档 | 359个文件内容全部相同；HEAD相同；快照工作区干净 | 不能推断用户本机此刻没有未上传修改；未fetch实时远端 |
| E-LOCALLOG | 上传包内 `build/g204-safe-debug` / `build/g204-safe-release` 的CTest LastTest.log及Cache | 日志10-15 16:20 CST各3/3 Passed，Cache分别Debug/Release | 这是本机历史日志，不是助手本轮在用户电脑运行；日志早于16:25:36提交，单凭日志不足以锁定最终字节 |
| E-RETEST | 上一轮083203快照由助手直接G++重编译和运行；本轮以内容一致性沿用 | G++13.3.0/C++20，两种配置 `-O0 -g` / `-O2 -DNDEBUG`，各3个测试退出0；各5组TCP回归退出0；4个可执行目标各编译两次，8次编译均无诊断 | 本轮没有重新编译/运行；助手环境无CMake/CTest，不能称助手独立运行了CMake Debug/Release CTest |
| E-REVIEW | 已阅读当前实现及G2-04合同；代码与上轮相同 | listener/连接经Channel；无旧main Poller.wait循环；closing→批末remove→erase；失败保留对象和错误退出路径存在 | 仅源码审查的失败路径不能写成故障注入通过；FIFO等属性的源码推理不等于独立时序测试 |
| E-HISTORY | 旧STATUS与历史对话记录 | 既有G2-01—03、Channel显式判断修正、基础解释和历史实验保留 | 不把独立lab未附的源码说成本轮已检查，也不把旧测试当作所有新路径验证 |

详细命令/日志来源、快照指纹和覆盖范围见 [10-15核验记录](sessions/2026-10-15-document-review.md)。旧STATUS的全部历史条目见 [原文归档](history/2026-10-15-before-replan/STATUS.md.txt)，其中“本轮/当前”仅指原记录时期。

## 3. 文件与任务状态

| 对象 | 源码事实 | 验证状态 |
| --- | --- | --- |
| `aegisio` | STATIC库：unique_fd/io_utils/epoll_poller/channel/event_loop | E-RETEST直接编译；本机CTest历史日志见E-LOCALLOG |
| `EventLoop` | 持有Poller、借用Channel；dispatching区分回调与批末；回调内增删拒绝，批末允许 | 动态登记、同批销毁、移除最后登记后退出场景通过；不承诺跨线程安全 |
| `defer_after_batch` | 仅当前Loop事件回调可入队；空任务/循环外/嵌套拒绝；FIFO执行本批任务；quit后完成清理 | 拒绝行为、非inline执行、批末清理有测试；FIFO顺序的完整证明为源码审查，未独立注入全部异常 |
| `echo_server` | EventLoop/Channel驱动；Client持有UniqueFd/Channel；连接表unique_ptr拥有；closing阻止后续业务 | 两种配置5组TCP回归通过；强制短写、全部RST/资源压力不在本次通过范围 |
| `channel_test` | 四组显式检查，末项采用不等比较与按位组合，保留原有效检查 | E-RETEST两种配置通过 |
| `event_loop_test` | 真实socketpair、两轮运行、身份/错误码、监听更新、移除不关闭fd | E-RETEST两种配置通过 |
| `event_loop_lifecycle_test` | 动态换注册、同批两个连接清理、无quit移除最后Channel后三种场景 | E-RETEST两种配置通过 |
| CMake/CTest | 3个add_test，每项TIMEOUT 5；5个构建目标（库＋4可执行） | 配置已审查，E-LOCALLOG各3/3；本轮无新CTest运行 |
| `tests/echo_integration.py` | 针对已启动服务，不自动启动/结束，未登记CTest | E-RETEST各5组通过；不得写成完整自动集成流水线 |
| 正式Buffer等后续模块 | 尚未落地；Echo现有逻辑可复用 | 不用计划日期勾选完成 |
| Sanitizer/Fuzz/CI/Benchmark | 尚无本项目对应完成证据 | 未运行/未实现的门槛留在原版本，不记为通过 |

## 4. 理解状态与尚未验证事项

历史已能解释：set_callback保存而非执行；output保存完整字符串、sent表示已发送；find(fd)成功不证明借用对象仍存活。以上保留，不重复从零讲。

待结合当前代码独立解释：新连接如何从accept到批末登记；事件如何由Loop/Channel到收发；closing如何走到remove/erase/fd释放；running与dispatching、quit为什么不跳过本批清理；set_events与update的区别；add_executable与add_test的区别。没有新回答就记待验收。

仍仅代码审查或尚未测试：系统调用失败注入、EINTR/等待错误恢复、remove失败保留对象的实际故障场景、强制短写/EAGAIN覆盖、全部RST/稳定性/资源上限。64KiB回归不保证短写一定发生。回调/延迟任务沿用当前不抛异常合同，当前defer不是有界通用任务系统，quit没有跨线程唤醒能力。

这些缺项按原阶段合同收尾或在B/C/H等对应功能包补齐；不得为赶进度删除，也不无故要求重写已通过实现。

## 5. Git与后续入口

快照 `git status --short --branch` 为 `## main...origin/main`，无文件修改；diff为空，未见版本标签。main与origin/main一致仅指打包时的本地追踪引用，不代表实时远端已核验。

正式仓库仍是 `/home/xxwwzz/project/AegisIO`；lab仍是 `/home/xxwwzz/aegisio-lab`。正式执行或应用文档补丁前，应检查届时真实HEAD和未提交修改；冲突时保留用户最新内容并重新对照。

下一步严格按 [CURRENT_TASK](CURRENT_TASK.md) 完成G2-04理解与收尾，再进入正式连接模块。2027-02-28和1320h属于排期目标/估算，不是本文件中的完成证据。
