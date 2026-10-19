# 当前任务：G2-04 收尾验收

更新依据：2026-10-15上传快照be16a9a，详见 [STATUS](STATUS.md)。**已有实现、现有回归通过、个人理解与收尾验收待完成。** 当前任务号不改为后续模块，不按新日历宣布G2或v0.9完成。

## 1. 本阶段目标和已有实现

EventLoop驱动listener/连接回调，保留二进制、多连接和半关闭回复；整批事件期间保持Client/Channel/fd存活，批次末再修改注册和销毁。`dispatching_`、受限 `defer_after_batch`、closing/统一关闭入口、新生命周期测试和Echo接线已经存在，不重新编写整块。

原始设计和教学合同完整保留在 [EVENTLOOP_ECHO_STEP2](EVENTLOOP_ECHO_STEP2.md)；旧任务清单原文见 [历史CURRENT_TASK](history/2026-10-15-before-replan/CURRENT_TASK.md.txt)。

## 2. 逐项收尾状态

| 原验收项 | 代码/测试证据 | 当前结论 |
| --- | --- | --- |
| running/dispatching；事件回调直接add/remove拒绝，批末允许 | E-REVIEW＋E-RETEST动态注册场景 | 已有实现且对应场景通过 |
| defer空任务/调用阶段限制、不inline执行；quit后本批清理 | E-RETEST动态注册/同批关闭；FIFO由E-REVIEW确认 | 现有场景通过；不夸大为所有异常或独立FIFO测试通过 |
| Client/Channel/fd整批存活，closing跳过后续业务 | E-RETEST对称双连接关闭轨迹 | 已验证既定场景 |
| remove成功后销毁，失败保留对象并退出 | 成功路径有E-RETEST；失败路径只有E-REVIEW | 成功已测，失败注入未测；不得整项笼统勾选通过 |
| listener与连接都经Channel，main无旧wait循环 | E-REVIEW＋TCP回归 | 已核实 |
| 原两个测试＋生命周期测试；空集合不挂起 | E-LOCALLOG本机历史各3/3；E-RETEST两种直接编译配置各3/3 | 已有证据；本轮未重跑CMake/CTest |
| 新EventLoop Echo五组TCP回归 | E-RETEST两种配置各通过 | 已有证据；不证明强制短写或所有压力场景 |
| 本人独立解释登记、分发、关闭三路径 | 尚无本轮个人回答 | 待验收 |

证据ID定义在STATUS。新的上传包与前一包359个文件字节相同，故沿用已有有效回归，不把文档审核说成一次新测试。

## 3. 当前真正要做的事

1. 对照自己的代码，连续讲清三个完整流程：accept→创建Client→设置Channel→批末登记；epoll事件→Loop查表→Channel→读写/兴趣更新；closing→本批跳过业务→批末remove→erase→UniqueFd关fd。
2. 在解释中指出running/dispatching的区别、按值捕获fd的作用、引用对象寿命、quit后的清理、remove失败不能erase、最后Channel移除后不能继续无限等的原因。缺口集中讲解，不逐个if拆多轮交付。
3. 核对本机当前HEAD/差异。若与已核验源码相同且证据有效，不重复相同代码测试；若有改动，只补覆盖实际风险的相关回归。
4. 收尾记录分别写代码状态、理解状态和未测项。只有解释与阶段必要证据通过后，才在一次正常任务收尾中切换CURRENT_TASK；本次文档补丁不提前切换。

## 4. 保留的实现边界

G2-04仍是单线程受限阶段。defer仅事件回调中同线程入队，不提供跨线程通知、循环外/嵌套投递、有界通用队列或异常隔离。Client由连接表unique_ptr持有；TcpConnection/shared-weak、通用任务、Timer属于后续演进，不在此次文档同步中偷偷加入源码。

read_from_client/write_to_client、原有有效检查和三项测试保留。系统错误注入和强制短写等缺项在STATUS保持可见，按原合同和后续连接/任务风险安排验证，不将它们抹去或称已通过。

## 5. 收尾后的下一功能块（尚未开始）

工时包B：复用lab Buffer与现有Echo收发，形成正式Buffer/Acceptor/TcpConnection/TcpServer，逐步验证连接状态、短写、半关闭和拥有关系。先读取已有lab成果，不从Phase 1重来。再进入C的eventfd有界投递/Timer；整个G2通过后进入ObserveKV接线。

具体时间预算见ROADMAP/DAILY_PLAN；当前仍停留在本文件的G2-04收尾，不因表格日期变化自动前进。
