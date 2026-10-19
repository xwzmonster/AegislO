# EPollPoller 第一课

> 历史课件：G2-01的原实现指导，既有Poller成果保留。当前任务见[CURRENT_TASK](CURRENT_TASK.md)，不能因本文写“当前G2-01”而回退或重复创建模块。以下完整内容按当时阶段理解。

当前任务 G2-01。以下是待实现的接口和练习，未提供完整实现。代码写在已有正式仓库 `/home/xxwwzz/project/AegisIO`。

## 一、本轮抽取什么

你已写过所有需要的 epoll 系统调用。本轮把它们集中到一个类，明确资源由谁拥有、上层通过什么接口调用。

| 当前 main 中的操作 | 新接口 |
| --- | --- |
| 创建 epoll 实例 | EPollPoller 构造函数 |
| 检查创建结果 | valid() |
| EPOLL_CTL_ADD | add(fd, events) |
| EPOLL_CTL_MOD | modify(fd, events) |
| EPOLL_CTL_DEL | remove(fd) |
| epoll_wait + 取出 fd/事件 | wait(active, timeout_ms) |

Poller 负责报告哪些 FD 发生哪些事件。accept、read、write、output/sent、EOF 判断仍由 Echo 示例执行。

## 二、先写头文件

新建 `include/aegisio/epoll_poller.h`：

```cpp
#ifndef AEGISIO_EPOLL_POLLER_H
#define AEGISIO_EPOLL_POLLER_H

#include "aegisio/unique_fd.h"

#include <array>
#include <cstdint>
#include <vector>
#include <sys/epoll.h>

struct ActiveEvent {
    int fd;
    std::uint32_t events;
};

class EPollPoller {
public:
    EPollPoller();

    EPollPoller(const EPollPoller&) = delete;
    EPollPoller& operator=(const EPollPoller&) = delete;

    bool valid() const noexcept;

    bool add(int fd, std::uint32_t events);
    bool modify(int fd, std::uint32_t events);
    bool remove(int fd);

    int wait(std::vector<ActiveEvent>& active, int timeout_ms);

private:
    UniqueFd epoll_fd_;
    std::array<epoll_event, 64> ready_events_{};
};

#endif
```

`std::array` 是固定长度数组；data() 取得元素指针，size() 取得容量。64 是单次最多取回的事件数，不是最多连接数。

`ActiveEvent` 是交给上层的一个值：哪个 FD、发生哪些事件。`wait` 的 vector 引用参数让函数把结果填入调用方的列表。

## 三、把所有权说清楚

Poller 的 `UniqueFd epoll_fd_` 只管理 epoll 实例。add 的 int fd 是要关注的连接编号，传入编号没有转移连接的所有权。

- Poller 销毁：其 epoll 实例 FD 被关闭。
- Client 销毁：其连接 FD 被关闭。
- remove(fd)：取消关注，连接本身仍然打开。

已有 UniqueFd 会负责析构关闭，因此本轮不需要在 Poller 析构函数中再手动 close。

## 四、构造函数与 valid

新建 `src/epoll_poller.cpp`，首先包含自己的头文件。构造函数用成员初始化列表创建资源：

```cpp
EPollPoller::EPollPoller()
    : epoll_fd_(::epoll_create1(EPOLL_CLOEXEC))
{
}
```

valid() 转发给 epoll_fd_.valid()。本轮沿用当前程序的错误方式：创建失败后由调用方检查 valid 并报告错误；不额外引入异常体系。

## 五、自己实现 add / modify / remove

add 的参考写法：

```cpp
bool EPollPoller::add(int fd, std::uint32_t events)
{
    epoll_event event{};
    event.events = events;
    event.data.fd = fd;

    return ::epoll_ctl(epoll_fd_.get(), EPOLL_CTL_ADD,
                       fd, &event) != -1;
}
```

modify 与 add 的结构相同，操作改成 EPOLL_CTL_MOD，并同样设置 data.fd。remove 使用 EPOLL_CTL_DEL 和 nullptr；只返回系统调用是否成功，不关闭传入的 fd。

底层方法返回失败时保留 errno，让上层立即 perror。避免底层和上层对同一错误重复打印。

## 六、自己实现 wait

合同如下：

1. 先 active.clear()，即使这次超时或失败也不能留下上次结果。
2. 调用一次 epoll_wait，传入 ready_events_.data()、转换为 int 的容量、timeout_ms。
3. 返回 -1：立即返回 -1，并保留 errno。这里不打印、不重试。
4. 返回 0：直接返回 0，active 为空。
5. 返回 n > 0：只遍历 [0, n)，将每项 data.fd 和 events 放入 active。
6. 返回 n。

这个初版 wait 对应一次系统调用。EINTR 在调用方沿用已有重试逻辑；当前服务使用 timeout_ms = -1，因此不引入有限超时重试时的截止时间计算问题。

## 七、替换 Echo 的调用

示例添加：

```cpp
#include "aegisio/epoll_poller.h"
```

创建并检查 Poller：

```cpp
EPollPoller poller;
if (!poller.valid()) {
    std::perror("epoll_create1");
    return 1;
}
```

监听 socket 和新连接使用 poller.add(fd, EPOLLIN)。创建失败的错误处理、注册新连接失败时的 clients.erase 等行为照旧。

等待部分改成：

```cpp
std::vector<ActiveEvent> active;

while (true) {
    int ready;
    do {
        ready = poller.wait(active, -1);
    } while (ready == -1 && errno == EINTR);

    if (ready == -1) {
        std::perror("epoll_wait");
        return 1;
    }

    for (const ActiveEvent& event : active) {
        const int fd = event.fd;
        const std::uint32_t events = event.events;
        // 放入现有的监听 socket / 客户端分支。
    }
}
```

上面是替换位置示意，不是完整 Echo。原来的 accept、读写和关闭逻辑需要保留在循环内部。

每次处理仍存活的连接后，用 uint32_t 重新计算 EPOLLIN / EPOLLOUT，再调用 modify。正常关闭时先 remove，再 erase Client；删除后 continue。

## 八、构建与检查

已有 CMakeLists.txt 的 add_library(aegisio STATIC ...) 中追加：

```cmake
src/epoll_poller.cpp
```

在正式仓库运行：

```bash
cmake --build build/cmake
./build/cmake/echo_server
```

复用原来的基本、多连接、64 KiB 二进制客户端脚本，再检查 EOF 是否按预期结束。Python 通过 socket 连接端口，客户端当前工作目录不决定它连接哪个仓库。

专门检查 Poller 的两个边界：同一个 active 列表在有事件后再次无事件等待应被清空；remove 后 socket 仍能进行 I/O，证明 Poller 未关闭它。可以用 socketpair 隔离验证。只有创建并注册了实际测试目标后，才把 CTest 作为验收命令。

## 九、这次要能解释

1. epoll_fd_ 与 client.fd 分别由哪个对象拥有和关闭？
2. 为什么 remove(fd) 不能直接 close(fd)？
3. 为什么 wait 每次都要清空 active？
4. 为什么读到新数据后需要 modify 开启 EPOLLOUT，发完后又要取消？

读写函数、资源上限和后续 Reactor 架构继续按当前路线推进。本任务完成只代表 Poller 模块提取通过，尚不等于完整 Reactor。

参考：[epoll_ctl](https://man7.org/linux/man-pages/man2/epoll_ctl.2.html)、[epoll_wait](https://man7.org/linux/man-pages/man2/epoll_wait.2.html)。
