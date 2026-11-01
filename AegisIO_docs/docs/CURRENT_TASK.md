# 当前任务：工时包B / 正式Buffer实现与边界测试

更新日期：2026-10-23（Asia/Singapore）。G2-04已按当前单线程阶段合同通过验收；实现/测试/理解证据与未测边界见[STATUS](STATUS.md)及[收尾记录](sessions/2026-10-20-g204-close.md)。整个G2及v0.9尚未完成。

## 1. 当前真实状态

- G2-04原有正确实现保留，不重新编写；正式16个源码/构建/测试文件与前包一致，本轮未重复正式回归。
- 已收到独立lab包，核对了src/buffer.h、buffer.cpp、buffer_demo.cpp与CMake。基础读写可复用，补充显式检查Debug/Release通过；ASan+UBSan因环境LeakSanitizer失败未通过。正式仓库仍无Buffer实现。
- 旧Buffer待补：peek/精确consume、前缀回收、容量上限、显式复制/移动策略、Release有效测试；当前进入用户独立正式化任务，编码与验收尚未完成。
- 新子任务编号不在本轮臆造，沿用已确认工时包B与模块名称定位。

## 2. 下一步连续完成的功能块

详细原理、接口骨架、错误合同、实现顺序、测试矩阵及命令见[BUFFER_STEP1](BUFFER_STEP1.md)。

1. 保留lab原实现与实验，不合并两个Git仓库；在正式库新增include/aegisio/buffer.h、src/buffer.cpp、tests/buffer_test.cpp。
2. 沿用string＋read_pos表示，复用readable_bytes/read/clear语义；新增peek/consume、compact、可配置max_bytes和观察接口。明确禁复制/移动，避免默认移动破坏源对象不变量。
3. 按任务合同先检查限额，再按需整理，最后追加；read保留最多读取语义，consume超量则拒绝。解释view借用和输入不自重叠前置条件。
4. 用户独立完成整个Buffer模块，将其加入现有aegisio库；登记buffer_test并设置TIMEOUT 5，保留原三项测试。
5. 集中提交Debug/Release各4项CTest与Buffer ASan/UBSan结果，附关键设计解释。通过后再提炼Acceptor/TcpConnection/TcpServer；当前不把未实现目标写成已经存在。

## 3. 本模块验收要求

- 空Buffer、空追加、二进制含NUL、连续追加/部分消费/全部消费、再次追加内容与顺序正确。
- 尾部空间不足时正确整理或扩容；未消费数据不丢失、不重复；区分可读长度、存储size与capacity。
- 超量consume、追加超限及长度计算溢出有明确合同；失败不破坏已有可读数据，限制检查发生在相应扩容/拷贝前。
- 说明单Buffer限额的统计口径，不将它等同全局内存预算或进程RSS上限；本轮采用PROJECT_SPEC的1 MiB作为可配置默认值；同时保持storage_bytes<=max_bytes，但不承诺capacity/RSS受同一数值严格约束。
- view/指针为借用，不跨会使其失效或改变含义的修改保存；容器size之外不能因capacity足够就直接作为已存在元素写入。
- Debug/Release的Buffer检查都实际生效，现有三项测试继续通过；按Buffer内存风险进行ASan/UBSan检查，结果独立记录，不冒称已有通过。
- 正式收发重构时复用原TCP回归；可控短写/EAGAIN、RST/失败注入等随连接模块与H补齐，不由Buffer单元测试替代。

## 4. 后续依赖与历史

Buffer → Acceptor及连接拥有关系 → TcpConnection/TcpServer → C的通用投递/eventfd/Timer。仍依据真实进度推进，保留2027-02-28目标与原范围；实际小时尚未提供，不用已完成的问答机械扣减1320h或宣称原每日表全部按期。

此前CURRENT_TASK原文保留于[收尾前任务快照](history/2026-10-20-g204-close/CURRENT_TASK.md.txt)；其中“待验收”仅指原记录时期。G2-04的完整设计合同继续见[EVENTLOOP_ECHO_STEP2](EVENTLOOP_ECHO_STEP2.md)。
