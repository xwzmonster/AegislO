# 当前入口说明（2026-10-15）

两个仓库已经建立，正式代码与文档布局保持不变，不重新导入、覆盖、初始化或搬迁。当前G2-04处于已有实现、现有回归通过、个人理解与收尾验收待完成。

先读[仓库README](../README.md)、[STATUS](docs/STATUS.md)、[CURRENT_TASK](docs/CURRENT_TASK.md)，再按[ROADMAP](docs/ROADMAP.md)/[DAILY_PLAN](docs/DAILY_PLAN.md)安排；原范围和逐项对应见[PROJECT_SPEC](docs/PROJECT_SPEC.md)/[REQUIREMENTS_TRACE](docs/REQUIREMENTS_TRACE.md)。协作规则见[根AGENTS](../AGENTS.md)。

以下为2026-09-15原始导入教程全文，保留作历史背景。其“今晚”“当前第一课”、旧3—4小时节奏、复制路径/命令只描述当时状态；不能在现有工作区照此重新导入或把它当新进度。当前操作一律以上方入口为准。

---

# AegisIO 项目文档包：从这里开始

编写日期：2026-09-15。适用对象：C/C++ 初学者，每天计划投入 3～4 小时，希望在 2026 年 11 月获得可展示的简历项目，之后完成长期路线。

这套材料可以叫“项目说明与实施文档”，其中包含项目说明书、技术设计、开发路线图、学习计划、验收规范，以及 Codex 协作说明。它记录的是计划与执行规则；当前不代表已经实现了网络库。

## 1. 到底放在哪里

| 内容 | 你的 WSL 路径 | 用途 |
| --- | --- | --- |
| 本文档包的全部内容 | `~/project/AegisIO/` | 正式项目的文档与进度入口，以后正式代码也放这里 |
| 现有学习程序与笔记 | `~/aegisio-lab/` | Hello、语法、RAII、线程、Socket、原始 epoll 等小实验 |

保留这两个目录及各自 Git 历史，不合并、不搬走已有学习代码。学习目录与正式项目并不互相包含。正式目录现在就可以存文档；学到项目骨架任务时再增加源代码和构建配置。

## 2. 把文档放进正式项目

1. 下载 `AegisIO_docs_2026-09-15.zip`。
2. 在 Windows 解压。
3. 在 WSL Ubuntu 终端执行：

```bash
cd ~/project/AegisIO
explorer.exe .
```

4. 将解压得到的 **`README.md`、`AGENTS.md`、`START_HERE.md` 和 `docs` 文件夹**复制进打开的 AegisIO 文件夹。压缩包里的文件已经按项目根目录排好，不要再嵌套一层 `AegisIO_docs_2026-09-15`。
5. 遇到同名文件时先查看差异并合并，保留已有内容；若确实还是空目录则可以直接复制。

Linux 已安装 `unzip` 时，也可以使用下列形式；把第一行的路径换成自己下载的真实路径：

```bash
unzip -n '/实际路径/AegisIO_docs_2026-09-15.zip' -d "$HOME/project/AegisIO"
```

`-n` 会跳过同名文件，因此它适合初次导入；若存在旧版文档，应手动合并并核对版本，不能把跳过当作更新成功。

在 WSL 确认位置：

```bash
cd ~/project/AegisIO
pwd
ls README.md AGENTS.md START_HERE.md docs/STATUS.md docs/CURRENT_TASK.md
```

目前这份下载交付没有操作你电脑上的两个目录；以上复制步骤才会把文档放进你的 WSL。

## 3. 哪些文件先看

| 文件 | 解决的问题 | 何时阅读/更新 |
| --- | --- | --- |
| [README.md](README.md) | 项目是什么，当前能做什么 | 初次阅读，发布时更新 |
| [AGENTS.md](AGENTS.md) | Codex 应怎样协作 | Codex 每次开始读取 |
| [项目说明书](docs/PROJECT_SPEC.md) | 完整目标、版本边界、技术亮点 | 初次和阶段切换 |
| [技术设计](docs/ARCHITECTURE.md) | 模块职责、线程、生命周期、后端演进 | 开发相应模块前 |
| [版本与里程碑](docs/ROADMAP.md) | 11 月交付范围、长期全部路线 | 每周复盘 |
| [逐日计划](docs/DAILY_PLAN.md) | 每天学什么、写什么、如何验收 | 每天看当前一行 |
| [当前进度](docs/STATUS.md) | 已验证与未验证的事实 | 每次会话结束 |
| [当前任务](docs/CURRENT_TASK.md) | 现在唯一正在做的任务 | 每次会话开始和结束 |
| [今晚的第一课](docs/DAY01_RESUME.md) | 从现有进度继续构建与调试 | 今晚使用 |
| [开发与学习协作](docs/WORKFLOW.md) | Codex 和网页版如何交接 | 初次使用 |
| [测试与验收](docs/TESTING.md) | 什么才算做完、哪些风险必测 | 每个功能完成时 |
| [性能实验](docs/BENCHMARK.md) | 如何拿到可复现的亮点证据 | 网络与 KV 可运行后 |
| [简历与演示](docs/RESUME.md) | 何时可以写，怎么讲 | 达到发布门槛后 |
| [参考资料](docs/REFERENCES.md) | 去哪里核对技术事实 | 按当天主题查阅 |
| [决策记录](docs/DECISIONS.md) | 为什么这样取舍 | 设计改变时 |
| [会话模板](docs/templates/SESSION.md) | 保存本次工作与交接摘要 | 每次会话复用 |
| [设计决策模板](docs/templates/ADR.md) | 记录新决策及其后果 | 架构变化时复用 |

今晚先看 `STATUS.md`、`CURRENT_TASK.md` 和 `DAY01_RESUME.md`。其余文件是后续查阅材料，不要求今晚全部学懂。

## 4. 今晚发给 Codex 的话

在已能访问 WSL 目录的 Codex 会话中，打开 `~/project/AegisIO`，粘贴：

```text
请用中文，先读取项目根目录 AGENTS.md、README.md、docs/STATUS.md、
docs/CURRENT_TASK.md、docs/DAY01_RESUME.md。
我的学习实验在 ~/aegisio-lab，正式项目在 ~/project/AegisIO。
我目前只完成旧计划 9 月 3 日之前的准备，Day 1 是否完成需要核对。
请只读检查这两个目录的文件、相关源码、构建配置与 Git 状态，
给出“已有证据、缺失证据、今晚从哪一小步开始”。
随后按教学结对模式带我完成 Day 1 尚未完成的部分。
可以直接协助本任务的环境排错和必要构建修复；学习代码先讲解、让我动手。
不要按日历跳到后面的任务。若某个目录不可访问，说明缺少什么输出。
结束时把实际验证结果写回 STATUS.md 与 CURRENT_TASK.md，
并给我一段能粘贴到网页版问知识问题的交接摘要。
```

检查不等于重新安装。已有工具和文件有效时直接继续，编译失败时先定位原因。今晚的完整验收标准在第一课文件中。

## 5. 使用边界

`AGENTS.md` 是项目级工作说明。Codex 的官方说明介绍了此文件的加载规则；在会话开头仍建议明确要求读当前任务和进度，因为普通 `docs/*.md` 不应假定会全部自动读入。[OpenAI 官方说明](https://learn.chatgpt.com/docs/agent-configuration/agents-md)

网页版讨论时主动贴出交接摘要、有关代码与报错。把“已经同步”落实为文件修改和可见证据，不依赖两个会话自动共享你电脑文件的假设。
