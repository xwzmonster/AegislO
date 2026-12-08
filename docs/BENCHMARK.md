# AegisIO v1.0 验证与性能实测

## 环境

2026-12-09，本地 WSL2 Ubuntu 22.04.5，内核 5.15.167.4-microsoft-standard-WSL2，Intel Core i7-1360P、16 个逻辑 CPU、7.6 GiB WSL 内存。Git 基线 `main@3d955a5` 加 v1.0 工作区改动。CMake 3.22.1、Ninja 1.10.1、GCC 11.4.0、Clang 14.0.0、Python 3.10.12、redis-tools 6.0.16。客户端和服务端同机回环，使用系统调度和默认 CPU 亲和性。

## CTest、Sanitizer 与 Fuzz

本地实测命令如下。真实 TCP 测试在允许本机回环的环境执行。

```bash
cmake -S . -B /tmp/aegisio-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build /tmp/aegisio-debug -j 3
ctest --test-dir /tmp/aegisio-debug --output-on-failure

cmake -S . -B /tmp/aegisio-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/aegisio-release -j 3
ctest --test-dir /tmp/aegisio-release --output-on-failure

cmake -S . -B /tmp/aegisio-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DAEGISIO_SANITIZER=address-undefined
cmake --build /tmp/aegisio-asan -j 3
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir /tmp/aegisio-asan --output-on-failure

cmake -S . -B /tmp/aegisio-tsan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DAEGISIO_SANITIZER=thread
cmake --build /tmp/aegisio-tsan -j 3
TSAN_OPTIONS=halt_on_error=1 ctest --test-dir /tmp/aegisio-tsan --output-on-failure

cmake -S . -B /tmp/aegisio-fuzz -G Ninja -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_BUILD_TYPE=Debug -DAEGISIO_BUILD_FUZZER=ON
cmake --build /tmp/aegisio-fuzz --target resp_parser_fuzz
cp -r tests/fuzz/corpus /tmp/aegisio-fuzz/fresh-corpus
/tmp/aegisio-fuzz/resp_parser_fuzz -seed=20261209 -runs=20000 -max_len=4096 \
  -artifact_prefix=/tmp/aegisio-fuzz/ /tmp/aegisio-fuzz/fresh-corpus
```

| 检查 | 本地 WSL2 结果 |
| --- | --- |
| Debug | 14/14，约 1.75 s |
| Release | 14/14，约 1.72 s |
| ASan + UBSan + LeakSanitizer | 14/14，约 1.92 s |
| TSan | 14/14，约 2.19 s |
| RESP2 Fuzz | 5 个初始种子，固定随机种子 20261209，20,000 次完成。ASan、UBSan 与退出泄漏检查均通过。日志在 `/tmp/aegisio-fuzz/fuzz-verified.log` |
| `redis-cli` | CTest 使用默认 RESP2 验证 PING、SET、GET 和 DEL |
| GitHub Actions | 本地解析了 YAML 和任务矩阵，使用同一组 CMake 入口运行测试。GitHub 托管执行待验证 |

改动前 Debug 基线 6/6。首次在沙箱内的 TCP 基线因监听 socket 返回 EPERM 仅 4/6，首次 Fuzz 的 LeakSanitizer 退出检查也受沙箱限制，均在沙箱外复跑通过。按同一基线方法重跑时，可将构建目录替换为新的路径。

## 吞吐、延迟和慢客户端

```bash
python3 -B bench/observekv_bench.py /tmp/aegisio-release/observekv --repetitions 3 \
  > /tmp/aegisio-bench-v1.0-final.jsonl
```

每轮起独立服务，预填 256 个长度 12 B 的 key 和 64 B 值，以及单独的 32 KiB 慢读者值。正常负载固定 16 个长连接、Pipeline 8、GET 命中率 100%。每连接预热 160 条，再测 1,600 条，每轮共 25,600 个实测请求，核对每个回复的内容。每组重复三轮，连接和待发送请求生成完成后开始计时。吞吐以完整收取且逐字节核对的正常请求数计。客户端分位数为单个 Pipeline 从发送开始到收到全部 8 个回复的耗时，表中是各轮分位数的中位数。

| 场景 | 中位 QPS | QPS 范围 | p50 µs | p95 µs | p99 µs |
| --- | ---: | ---: | ---: | ---: | ---: |
| 单 Reactor、全局锁 | 70,564.8 | 67,881.4–80,578.6 | 1,550.9 | 3,739.1 | 5,380.6 |
| 单 Reactor、16 分片 | 83,019.9 | 80,396.4–84,482.9 | 1,375.8 | 2,977.6 | 3,962.2 |
| 4 工作 Loop RR、全局锁 | 81,890.2 | 81,134.9–82,083.0 | 1,411.2 | 2,979.2 | 3,959.9 |
| 4 工作 Loop RR、16 分片 | 80,612.7 | 80,528.6–81,828.4 | 1,398.7 | 3,075.3 | 4,187.0 |
| 慢读对照，无慢读者 | 74,556.5 | 71,053.1–81,225.5 | 1,504.3 | 3,399.3 | 4,815.9 |
| 加 1 个慢读者，高水位 16 KiB | 78,476.3 | 73,822.7–79,403.7 | 1,457.5 | 3,143.4 | 4,291.4 |
| 加 1 个慢读者，高水位 1 MiB | 76,191.8 | 75,779.6–76,500.8 | 1,495.7 | 3,276.5 | 4,384.9 |

慢读对照固定 4 工作 Loop、16 分片、SO_SNDBUF 请求值 8192、慢端 SO_RCVBUF 请求值 8192、64 MiB 总缓冲预算。慢连接发送 24 个 32 KiB GET 后保持不读，正常客户端在同一时间继续读取自己的回复。高/低水位分别配置为 16/4 KiB 和 1024/512 KiB。高阈值超过该负载能产生的排队载荷，相当于在此负载尺度上关闭了水位暂停，同时保留硬上限。

| 慢读者场景 | 采样时已执行的慢请求 / 24 | 慢端应用已读取回复 | 三轮采样的服务 TCP 缓冲堆字节 | 三轮正常请求结果 |
| --- | ---: | ---: | ---: | --- |
| 16 KiB 高水位 | 1/24，每轮 1 次暂停 | 0 | 33,500 | 每轮 25,600/25,600 |
| 1 MiB 高水位 | 24/24，均未暂停 | 0 | 1,049,618 | 每轮 25,600/25,600 |

缓冲数据是正常负载结束、慢连接关闭前的快照。各轮关闭后缓冲预算归零，分配拒绝和连接拒绝均为零。两组慢读 QPS 的范围重叠，采样显示明显的缓冲占用差距。4 工作 Loop 的全局锁与分片锁在这组负载上的吞吐范围也重叠。该实验的 key 集合小，客户端使用 Python 线程，主机与 WSL 调度噪声和客户端处理开销均影响结果，尚无锁竞争计时、独立客户端主机或开放环路证据。原始每轮 QPS、p50/p95/p99、服务端延迟和 Lag 快照见 JSONL。

### redis-benchmark 互通负载

同一脚本以 4 工作 Loop、16 分片另跑一次 redis-benchmark。实际命令如下，其中端口由本轮服务分配。

```bash
redis-benchmark -h 127.0.0.1 -p 33973 -c 16 -n 25600 -P 8 -d 64 \
  -r 256 -e --precision 3 GET __rand_int__
```

工具报告完成 25,600 条 GET，约 1,113,043.5 req/s。输出分布中首个达到 50%、95%、99% 的延迟点为 0.065、0.116、0.180 ms。并行 Pipeline 在客户端达到目标时已有部分批次发出，服务端计到 25,697 条 GET，回包字节数与 64 B 命中回复核对通过。Redis 6.0.16 的 CONFIG 探测收到未知命令，脚本记录了该单独的探测诊断。这里执行的是 ObserveKV 服务，客户端计时口径与上表的整批往返不同。

## 延迟口径和后续实验

- 命令处理耗时从完整命令可执行到回复排队完成或失败。它覆盖分片锁等待、命令执行和序列化。
- Loop Lag 每 100 ms 采样预定执行到实际检查时刻的偏差。直方图有限桶为 1、2、4、8… µs，分位点取桶上界。超过最大有限桶单独报告，空直方图显示 null。全局分位点使用合并后的桶。
- v1.5 在相同负载比较 LT/ET、读写预算与公平性。v2.0 比较 Callback/Coroutine 与 RR/P2C/加权调度。v3.0 保持相同协议、线程与预算对照 epoll/io_uring。后续需要单列跨机器、固定 CPU 预算、RSS 与锁等待证据。
