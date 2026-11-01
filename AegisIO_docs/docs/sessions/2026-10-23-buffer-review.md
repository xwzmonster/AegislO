# 2026-10-23 lab Buffer审查与正式化任务

## 当前结论

G2-04已通过并保留。正式16个相关文件与上一包同字节；收尾文档补丁9目标均匹配。lab基础Buffer已审查和复验，可复用string＋read_pos及原有read/clear语义。正式Buffer、测试及CMake接入尚待用户完成，不能标记RT-008整体通过。

正式HEAD：9d6c284b5f9c2ac9dba7b8d16030e74ebec840e7；lab HEAD：93b8ebb85689b392eab64feb62c70c0f3bd72343。未访问实时WSL；没有修改源码、构建配置、原测试或Git历史。

## 实测

环境G++13.3.0，-std=c++20 -Wall -Wextra -Wpedantic；没有CMake/CTest/Ninja/Clang。全部8次编译退出0、无诊断。下面的运行结果分别记录，不能统称全部通过：

| 可执行程序 | 配置 | 运行结果 |
| --- | --- | --- |
| 原buffer_demo | -O0 -g | 退出0，原assert检查通过 |
| 临时显式probe | -O0 -g | 退出0，空、read(0)、NUL/0xff、超量read、复用、10000次交错操作内容检查通过 |
| 原buffer_demo | -O2 -DNDEBUG | 退出0但assert被禁用，不算有效Release检查 |
| 临时显式probe | -O2 -DNDEBUG | 退出0，显式判断仍有效，上述场景通过 |
| 原buffer_demo | -O1 -g -fsanitize=address,undefined | 退出1，LeakSanitizer环境错误，未通过 |
| 临时显式probe | 同上 | 退出1，LeakSanitizer环境错误，未通过 |
| 存储观测副本 | -O0 -g -DSTORAGE_PROBE | 可读1、存储10001、capacity15360；副本只增加只读观察方法 |
| 默认移动probe | -O0 -g | destination内容c；移出源readable_bytes为18446744073709551614；未执行越界读取 |

LeakSanitizer报错包含Can't open /proc/.../task及fatal error；本轮未关闭检查来声明通过。此失败不是已定位的Buffer内存错误，也不证明Buffer没有内存问题。WSL正式实现需运行自己的ASan+UBSan。

完整命令、原始输出和临时probe源码见[verification JSON](2026-10-23-buffer-verification.json)。存储capacity和移动后数值是当前实现/平台实测，不能当C++标准跨实现固定值。旧Buffer在现有demo合同下的成果保留；这些缺项是在扩展为正式组件前解决。

## 下一整个任务

按[BUFFER_STEP1](../BUFFER_STEP1.md)连续完成正式头文件/实现/测试与构建接入。保留原数据表示与有效逻辑；补查看/消费分离、整理/容量限额、view合同和复制/移动策略。核心方法体由用户实现。

期望新增buffer_test后Debug/Release各4项通过；Buffer内存检查单独验证。原源码未变的Echo无需为本次审查重复TCP回归；未来连接收发重构时继续复用既有TCP回归并补强制短写/失败场景。

实际有效小时未提供，不虚构剩余工时；原版本目标/完整范围保持。用户拿到任务不等于编码或个人理解已验收。当前文档补丁是准确内容提案，未写回用户WSL。
