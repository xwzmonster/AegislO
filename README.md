# AegisIO

AegisIO 是面向 Linux 的 C++20 epoll LT 网络库。仓库包含使用同一套 TcpServer 和 TcpConnection 的 Echo 示例和 RESP2 内存 KV 服务 ObserveKV。实现进度和验收记录见 [PROJECT_STATE.md](docs/PROJECT_STATE.md)。

## 构建与测试

需要支持 C++20 的 GCC 或 Clang、CMake 3.20+、Ninja 和 Python 3。安装 Redis 工具后，集成测试也会用 `redis-cli` 验证联通。

```bash
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug
ctest --test-dir build/debug --output-on-failure
```

Echo 监听 `127.0.0.1:19090`，跑 CTest 时应释放该端口。ObserveKV 集成测试由内核选取回环端口。Release、Sanitizer、Fuzz 和压测命令见 [BENCHMARK.md](docs/BENCHMARK.md)。

## ObserveKV

```bash
build/debug/observekv --port 6380 --workers 4 --shards 16
redis-cli -h 127.0.0.1 -p 6380 PING
redis-cli -h 127.0.0.1 -p 6380 SET demo hello PX 30000
redis-cli -h 127.0.0.1 -p 6380 GET demo
```

ObserveKV 支持 RESP2 命令数组、按连接有序 Pipeline、二进制 key/value，以及 `PING [message]`、`SET key value [EX seconds|PX milliseconds]`、`GET`、`DEL`、`EXISTS` 和 `INCR`。SET 不带 TTL 时清除旧 TTL，INCR 保留已有 TTL。服务默认绑定回环地址，数据驻留进程内存。

| 参数 | 默认值与作用 |
| --- | --- |
| `--port` | 6380，0 由内核分配并打印实际端口 |
| `--workers` | 0，监听 Loop 同时处理连接。正数表示独立工作 Loop 数量 |
| `--reuse-port` | 默认关闭。开启后各工作 Loop 独立监听同一个端口，由内核分流 |
| `--shards` | 16，设为 1 可运行同语义的全局锁对照 |
| `--frame-limit` | 256 KiB，RESP2 单帧字节上限。每帧至多 1024 个参数 |
| `--buffer-limit` | 1 MiB，单连接的输入、输出各自的硬上限 |
| `--high-water` / `--low-water` | 输出积压达到 512 KiB 暂停读取和命令处理，降到 256 KiB 恢复。默认阈值随 buffer-limit 调整 |
| `--max-connections` | 1024，跨 Loop 的连接名额，含已接受待注册连接 |
| `--buffer-budget` | 64 MiB，所有连接输入和输出 Buffer 的堆分配总额度 |
| `--send-buffer` | 0，使用内核默认值。指定字节数可为慢客户端实验设置 SO_SNDBUF |

向 ObserveKV 进程发送 `SIGUSR1` 可在标准输出读取一行 JSON 指标。用 `SIGINT` 或 `SIGTERM` 停止时，进程注销连接、join 工作线程并输出最终快照。应用缓冲分配、内核 socket 队列、KV 数据和进程 RSS 的计量边界见 [ARCHITECTURE.md](docs/ARCHITECTURE.md)。

## 文档与路线

- [功能追踪及实测状态](docs/PROJECT_STATE.md)
- [架构、生命周期与线程归属](docs/ARCHITECTURE.md)
- [验证和性能实验](docs/BENCHMARK.md)
- [仓库开发约定](AGENTS.md)

v1.5 推进 epoll ET，v2.0 推进 C++20 Coroutine 和 EdgePulse 调度，v3.0 推进原生 io_uring。各项验收以功能表为准。
