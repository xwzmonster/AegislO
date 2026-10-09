# AegisIO

**学习与开发中；尚未发布网络库版本。** 文档初始基线：2026-09-15；当前进度更新：2026-10-08。正式工程已有静态库、EPollPoller、Channel 和 epoll LT Echo 示例。构建入口见 [仓库 README](../README.md)。当前实现状态请以 [STATUS](docs/STATUS.md) 与实际代码、测试为准。

AegisIO 计划参考 Muduo 的 Reactor 与 one-loop-per-thread 设计思想，逐步实现 Linux C++20 异步网络库，并通过内存 KV 服务 ObserveKV 验证网络收发、协议解析、可观测性和慢客户端保护。

Muduo 是基于 Reactor 的多线程 C++ 网络库，是本项目的设计学习来源。[Muduo 官方仓库](https://github.com/chenshuo/muduo)

## 2026 年 11 月交付目标

首版目标名称：**AegisIO v0.9 / ObserveKV：可观测的 epoll 网络库与 RESP2 子集内存 KV 服务。**

- epoll LT、非阻塞 TCP、单 EventLoop 基线、连接与缓冲区管理。
- RESP2 命令请求增量解析、Pipeline、PING/SET/GET/DEL。
- Per-Loop Metrics、Loop Lag、服务端处理延迟直方图。
- 单连接输出高低水位与硬上限，限制协议输入规模和连接数量。
- 自动测试、Sanitizer、CI、可复现 Benchmark 和演示资料。

多 EventLoop 线程池及更多命令是达成核心验收后的增强项。首版的项目亮点是“能用实验解释运行时行为”，性能结论等待实测。

## 长期完整目标

后续完成多线程运行时、ObserveKV TTL 与 Hash Sharding、全局缓冲区预算、EdgePulse 遥测网关、负载感知调度、SO_REUSEPORT、epoll ET、Callback/Coroutine 双 API，以及原生 io_uring 异步 Accept/Recv/Send/Cancel。

以上内容目前均为规划，不能当作已完成能力宣传。

## 文档入口

- [导入文档和今晚开始方法](START_HERE.md)
- [项目说明与完整边界](docs/PROJECT_SPEC.md)
- [架构设计](docs/ARCHITECTURE.md)
- [版本路线](docs/ROADMAP.md) / [逐日执行计划](docs/DAILY_PLAN.md)
- [当前进度](docs/STATUS.md) / [当前任务](docs/CURRENT_TASK.md)
- [测试验收](docs/TESTING.md) / [性能实验](docs/BENCHMARK.md)
- [Codex 与网页版协作](docs/WORKFLOW.md)

## 仓库约定

`~/aegisio-lab` 存学习实验和知识笔记；`~/project/AegisIO` 存正式实现、测试、设计文档和实验报告。两个仓库分别维护。正式目录已包含 `include/aegisio/`、`src/` 和 `examples/echo/`；本目录保存项目文档，代码位于上一级仓库目录。

目标环境为 Linux，日常可使用 WSL 2 中的 Ubuntu；C++20 是语言标准，不代表初版已有协程。正式项目当前目标为 `aegisio`、`echo_server` 和 `channel_test`；构建命令见上一级仓库 README。当前执行 G2-03 EventLoop，详见 [当前课程](docs/EVENTLOOP_STEP1.md)，不再从第一课重做。

## 来源记录

计划从独立实现开始。阅读、复制或改编第三方代码时及时记录来源与所需声明；是否可称“参考设计自行实现”取决于实际过程。如果主要在 Muduo 源码上修改，就按“基于 Muduo 二次开发”描述。发布前检查仓库中的第三方来源记录与实际代码一致。
