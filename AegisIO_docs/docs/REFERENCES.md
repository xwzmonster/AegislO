# 参考资料与阅读方法

核对日期：2026-09-15。技术事实以实际目标环境和对应官方文档为准；本项目的排期、预算和参数是项目决策，不是文档保证。

| 资料 | 用在什么任务 | 阅读重点 |
| --- | --- | --- |
| [Muduo 官方仓库](https://github.com/chenshuo/muduo) | G1 之后对照设计 | Reactor 模块、one-loop-per-thread、回调与连接管理 |
| [Muduo License](https://github.com/chenshuo/muduo/blob/master/License) | 实际参考/引入源码与发布核对 | 跟随实际来源保留声明，记录改编部分 |
| [Linux epoll 手册](https://man7.org/linux/man-pages/man7/epoll.7.html) | 原始 Echo 与 LT/ET | 就绪事件、LT/ET、非阻塞与 EAGAIN |
| [Redis RESP 规范](https://redis.io/docs/latest/develop/reference/protocol-spec/) | Parser | 数组、bulk 字节长度、响应类型与边界 |
| [Redis Pipeline](https://redis.io/docs/latest/develop/using-commands/pipelining/) | Pipeline 与慢客户端 | 多请求连续发送和待回复内存 |
| [Redis Benchmark](https://redis.io/docs/latest/operate/oss_and_stack/management/optimization/benchmarks/) | 性能实验 | 客户端、并发、Pipeline 和比较条件 |
| [Clang ThreadSanitizer](https://clang.llvm.org/docs/ThreadSanitizer.html) | 线程与 CI | 构建、支持环境、报告和开销 |
| [Linux io_uring 手册](https://man7.org/linux/man-pages/man7/io_uring.7.html) | v3.0 | 提交/完成队列、异步数据操作 |
| [OpenAI AGENTS.md 官方说明](https://learn.chatgpt.com/docs/agent-configuration/agents-md) | 本地协作 | 项目说明文件的加载与作用范围 |

第一课的工具语法还可以查本机 `g++ --help`、`cmake --help`、GDB 的 `help` 和 `git help`；它们对应你实际安装的版本。CMake 示例是此文档给出的最小配置，仍需在本机验证，不意味着已经验证用户环境。

每次只围绕一个问题读：先提出问题 → 看相关一小节/函数 → 关掉资料自己画流程或写实验 → 对照输出 → 记录差异。G1 前不要求逐文件读完 Muduo；能写原始 epoll 后再比较它为什么抽象出 EventLoop、Channel 和 TcpConnection。

参考代码时记录 URL、版本/提交与使用方式。性能结论不能直接继承别人的测试，必须在自己的实现与环境中复现。
