# 《面向高频量化回测与模拟交易的极速撮合引擎》8周精细研发与进阶计划

> **课题属性**：软件工程本科毕业设计（QDev 方向）  
> **指导模式**：Agent 专属导师启发式教学与结对编程（Pair Programming）  
> **开发环境（双环境）**：  
> 　① **开发机**：Windows + WSL2 (Ubuntu 22.04.5) + GCC 12.3 / Clang 15 + CMake 3.22 + Ninja —— 写代码、编译、单测、功能级 Benchmark  
> 　② **度量机**：ThinkPad T480s（8 代 Intel Kaby Lake-R）+ VMware Fusion + Ubuntu 22.04 虚拟机（开启 vPMC）—— 硬件性能计数器、火焰图、论文最终数据  
> **核心指标**：热点路径零动态内存分配（Zero `malloc`）、微秒/亚微秒级撮合延迟、单核百万级（Mops/s）吞吐量。

---

## 阶段规划概览

```
Week 1-2：阶段一 · 核心骨架与原型搭建 (Prototype & Baseline)      [+ Week 1 度量机 vPMC 可行性验证]
Week 3-5：阶段二 · 体系结构极致优化 (Hardware-Conscious Optimization)
Week 6-7：阶段三 · 纳秒基准测试与瓶颈排查 (Benchmarking & Profiling) [全部在度量机上采集]
Week 8  ：阶段四 · 毕业论文成稿与答辩攻防 (Thesis & Defense Preparation)
```

---

## 双环境架构与分工

### 1. 为什么需要两套环境？
WSL2 运行在 Hyper-V 托管的轻量虚拟机中，Hyper-V **不向 WSL2 客户机暴露 CPU 的 PMU（Performance Monitoring Unit）**。实测结果（2026-12-09）：

```
perf stat -e cycles,instructions,cache-misses,branch-misses,L1-dcache-load-misses
→ 全部 <not supported>
```

而本课题第五章的核心论据（IPC、L1-D Cache Miss、分支预测失败率）**必须依赖 PMU 硬件计数器**。因此引入第二台机器专门负责硬件级度量。

### 2. 分工矩阵

| 能力 | WSL2 开发机 | T480s VMware 度量机 |
| :--- | :---: | :---: |
| 编写代码 / 编译 / GDB 调试 / GTest | ✅ 主力 | ✅ 可用 |
| `__rdtsc()` 纳秒计时、Google Benchmark | ✅（仅用于开发自测） | ✅ **论文数据来源** |
| 大页内存 `MAP_HUGETLB` | ✅ | ✅ |
| `perf stat` 硬件事件（cycles / instructions / cache / branch） | ❌ | ✅（依赖 vPMC） |
| `perf record` 火焰图 | ⚠️ 仅软件时钟采样 `cpu-clock` | ✅ 硬件事件采样 |

### 3. 代码同步流程

```mermaid
flowchart LR
    A["WSL2 开发机<br/>~/projects/hft_matching_engine"] -->|git push| R["远程仓库<br/>(Gitee / GitHub 私有库)"]
    R -->|git pull| B["T480s Ubuntu VM<br/>~/projects/hft_matching_engine"]
    B --> C["cmake -DCMAKE_BUILD_TYPE=Release<br/>perf stat / perf record"]
    C -->|"结果 CSV / SVG 提交回 docs/results/"| R
```

> [!IMPORTANT]
> **数据一致性原则**：论文中出现的**所有**性能数字（延迟分位数、吞吐量、PMU 指标）统一在 T480s 度量机上、同一编译器版本与同一编译选项下采集。WSL2 上的数字只用于开发期自测，不进入论文。

### 4. 风险与退路（Risk & Fallback）

| 风险 | 说明 | 退路 |
| :--- | :--- | :--- |
| **R1：vPMC 在 macOS 宿主上不可用** | VMware Fusion 12+ 在 macOS Big Sur 及以后基于 Apple Hypervisor.framework 运行，Broadcom 文档指出该模式下 vPMC 可能不受支持，勾选后虚拟机可能无法开机 | **Plan B**：用 U 盘制作 Ubuntu 22.04 Live USB，在 T480s 上**直接从 U 盘启动**（不安装、不动硬盘），即可获得原生 PMU；把 perf 和编译产物放在 U 盘持久化分区或第二块 U 盘里 |
| **R2：笔记本降频导致数据抖动** | T480s 为 15W 低压 U，Turbo Boost 与温控降频会显著放大测量方差 | 插电源、固定 VM vCPU 数、每组实验重复 ≥ 10 次取中位数并报告标准差；Benchmark 前预热 |
| **R3：虚拟化引入的度量偏差** | VM Exit、vCPU 调度会污染尾延迟（P99.9） | 论文“实验环境”一节如实声明虚拟化环境；对比实验（Naive vs Flat）在同一环境下进行，**相对提升比**依然成立 |

---

## 阶段一：核心骨架与原型搭建（Week 1 ~ Week 2）

> **目标**：跑通基础业务逻辑，建立 baseline，设计热点路径“零动态内存分配”的基础设施。

### Week 1：工程脚手架与静态内存池（Memory Arena）设计

#### 1. 前置底层原理学习
- **操作系统虚存与系统调用**：理解 `malloc`/`free` 底层为何调用 `brk`/`mmap`，分析用户态到内核态切换（Context Switch）的开销。
- **内存碎片与缺页异常（Page Fault）**：理解初次触碰虚拟页时的缺页中断开销，以及为何需要系统启动时预分配并热身（Warm-up）。
- **内存对齐与缓存行**：深入理解 64 字节 CPU Cache Line，推导 `alignas(64)` 为什么能避免单对象跨越两个缓存行导致的惩罚。

#### 2. 每周硬核产出 (Milestones)
- **代码产出**：
  - 现代化 CMake 脚手架（集成 `-O3`, `-march=native`, `-Wall -Wextra -Werror`，接入 C++20 强检查）。
  - 固定块内存池模板 `FixedBlockMemoryPool<T, BlockCount>`：基于静态侵入式 Free-List 实现 $O(1)$ 分配与释放。
  - 基础单元测试（验证无内存泄漏、重用回收块地址正确、64 字节地址对齐断言）。
- **环境产出（度量机 vPMC 可行性验证，务必在 Week 1 完成，不要拖到 Week 7）**：
  - 在 T480s 的 VMware Fusion 中新建 Ubuntu 22.04 VM：设置 → 处理器和内存 → 高级选项 → 勾选 **“启用代码分析应用程序（Enable code profiling applications）”**。
  - 在 VM 内执行验收命令，**cycles / instructions / branch-misses 必须出现真实数值，而不是 `<not supported>`**：
    ```bash
    perf stat -e cycles,instructions,cache-references,cache-misses,branch-misses,L1-dcache-load-misses -- ls /
    ```
  - 验收失败（VM 无法开机或事件不支持）→ 立即切换风险表中的 **Plan B（Ubuntu Live USB 原生启动）**。
  - 记录度量机基线信息到 `docs/results/machine_info.txt`：`lscpu`、`uname -r`、`g++ --version`、VMware Fusion 与 macOS 版本、VM 分配的 vCPU 与内存。
- **架构草图**：
  - `docs/diagrams/memory_pool_layout.png`：绘制连续大块虚拟内存布局、Chunk 头指针与 Free-List 侵入式链表指向图。
  - `docs/diagrams/dual_env_workflow.png`：双环境（WSL2 开发机 ↔ T480s 度量机）代码同步与数据采集流程图。

#### 3. 结对 Review & 研讨节点
- **代码审查 1.1**：审查内存池中 `reinterpret_cast` 的类型安全性，排查未定义行为（Undefined Behavior, UB）与对象生命周期（Placement new 与显式析构）。
- **环境验收 1.2**：把度量机上 `perf stat` 的完整输出贴给导师，确认 vPMC 透传成功、事件计数合理。
- **启发式提问**：*“当你的 `FixedBlockMemoryPool` 耗尽时，低延迟交易系统的标准做法是抛出异常、自动扩容（动态 `malloc`）、还是提前告警拦截？为什么？”*

---

### Week 2：极简订单簿（Naive LOB）与撮合算法验证

#### 1. 前置底层原理学习
- **限价订单簿（LOB）机制**：深入理解 Price-Time 优先（FIFO）撮合原则，区分 Limit、Market、Cancel、Amend 四类基础指令。
- **标准 STL 容器的微观缺陷**：以 `std::map<double, std::list<Order>>` 为例，剖析红黑树每个节点离散 `new` 对 CPU L1/L2 Cache 的破坏机理（Pointer Chasing 灾难）。

#### 2. 每周硬核产出 (Milestones)
- **代码产出**：
  - 核心领域模型抽象：`OrderId`, `Price` (整型定点数，禁止 `double`), `Qty`, `Side`。
  - 基于 STL 的基准订单簿 `NaiveOrderBook`，跑通简单的撮合流程（买卖订单交叉即撮合，生成 `TradeEvent`）。
  - 验证用测试集（包含委托单追加、撤单、部分成交、完全成交等边界测试用例）。
- **架构草图**：
  - `docs/diagrams/matching_fsm.png`：订单状态迁移状态机（New -> PartiallyFilled -> Filled / Canceled）。

#### 3. 结对 Review & 研讨节点
- **代码审查 1.2**：检查价格字段的浮点数陷阱。强制引入 C++20 强类型别名与整型定点数表示（如 100.50 元表示为 1005000，消除浮点数精度截断与比较开销）。
- **启发式提问**：*“在纳秒级路径上，为什么 `double` 类型的比大小可能会阻止编译器进行高效寄存器优化？定点数整数在硬件层面有哪些指令级优势？”*

---

## 阶段二：体系结构极致优化（Week 3 ~ Week 5）

> **目标**：重构 Naive OrderBook，全面推行扁平化、连续内存与侵入式数据结构，榨干 CPU 缓存。

### Week 3：扁平化订单簿与侵入式双向链表（Intrusive List）

#### 1. 前置底层原理学习
- **CPU 空间局部性（Spatial Locality）**：理解 CPU 硬件预取器（Hardware Prefetcher）如何在连续物理/虚拟地址下以最快速度预取下几个缓存行。
- **侵入式数据结构（Intrusive Data Structure）**：理解与 `std::list` 相比，为什么将 `prev`/`next` 指针直接内嵌在 `Order` 结构体中能实现零额外分配与 $O(1)$ 原地摘链。

#### 2. 每周硬核产出 (Milestones)
- **代码产出**：
  - 手写零堆分配双向侵入式链表 `IntrusiveDoublyLinkedList<Order>`。
  - 紧凑价格档位 `PriceLevel`：内含该价格档的总挂单量、订单数、以及侵入式订单链表头尾指针。
  - 订单全局查找表（Handle Table / Flat Array Map）：支持根据 `OrderId` 实现 $O(1)$ 寻址并执行极速撤单（Cancel）。
- **架构草图**：
  - `docs/diagrams/flat_lob_architecture.png`：绘制扁平档位与侵入式订单节点之间的内存排布与指针拓扑图。

#### 3. 结对 Review & 研讨节点
- **代码审查 2.1**：审查 `Order` 结构体的大小。使用 `sizeof(Order)` 严苛验证其是否恰好压缩在 32 字节或 64 字节之内，杜绝隐式内存填充（Structure Padding）。
- **启发式提问**：*“如果在多线程环境中，`PriceLevel` 的总挂单量和 `Order` 放在同一个 Cache Line 里，会发生什么？单线程撮合下我们该如何利用这一特性提升吞吐？”*

---

### Week 4：消除间接寻址与指令级优化（Branchless & CRTP）

#### 1. 前置底层原理学习
- **现代超标量 CPU 流水线与分支预测器（Branch Predictor）**：深入理解条件跳转指令如何导致流水线停顿（Pipeline Flush），计算一次分支预测失败的 15~20 个周期惩罚。
- **虚函数开销剖析**：理解虚函数表（vtable）寻址造成的二次间接寻址、以及虚调用对编译器内联函数（Inlining）的阻断。

#### 2. 每周硬核产出 (Milestones)
- **代码产出**：
  - 引入 C++20 `[[likely]]` / `[[unlikely]]`，对撮合热点路径（如价格不交叉、订单直接完全成交）进行静态分支预测倾斜。
  - 使用 CRTP（静态多态）或模板策略重构事件监听器 `TradeEventListener`，彻底清除系统中的 `virtual` 关键字。
  - 热点路径强制 `inline` / `[[nodiscard]]` 标记。
- **架构草图**：
  - `docs/diagrams/pipeline_branch_optimization.png`：撮合循环执行路径的指令分支图（Cold Path vs Hot Path）。

#### 3. 结对 Review & 研讨节点
- **代码审查 2.2**：使用 Compiler Explorer (Godbolt) 查看撮合核心循环生成的汇编代码。确认没有出现 `call` 虚函数指令，检查关键路径是否被完全内联。
- **启发式提问**：*“如何利用位运算（Bitwise operations）或三元运算符将一个带有 `if-else` 的订单数量最小削减逻辑转化为无分支（Branchless）代码？”*

---

### Week 5：无锁 SPSC 事件环形缓冲区与零拷贝流水线

#### 1. 前置底层原理学习
- **C++11 内存模型与原子内存序**：深入理解 `memory_order_relaxed`、`acquire`、`release`、`seq_cst`。掌握写缓冲（Store Buffer）与无效队列（Invalidate Queue）的硬件行为。
- **伪共享（False Sharing）与 MESI 协议**：理解两个核同时写同一个 Cache Line 造成的 Cache Line Bouncing 现象。

#### 2. 每周硬核产出 (Milestones)
- **代码产出**：
  - 单生产者单消费者（SPSC）无锁环形队列 `LockFreeSPSCQueue<T, Capacity>`。
  - 使用 `alignas(64)` 对读索引（`head_`）与写索引（`tail_`）进行物理隔离，彻底消灭伪共享。
  - 搭建独立事件驱动流水线：输入订单事件入队 -> 撮合核心核独占处理 -> 输出成交回报出队。
- **架构草图**：
  - `docs/diagrams/spsc_ring_buffer.png`：绘制 SPSC 队列的 Ring Buffer 内存布局及生产者/消费者的 Cache Line 隔离图。

#### 3. 结对 Review & 研讨节点
- **代码审查 2.3**：逐行推演 SPSC 队列原子操作的内存序正确性。严查是否滥用性能低下的全局栅栏 `seq_cst`。
- **启发式提问**：*“为什么单生产者单消费者模式下，`head` 和 `tail` 的更新只需要 `acquire-release` 语义而不需要 CAS（Compare-And-Swap）强原子操作？”*

---

## 阶段三：基准压测与性能度量（Week 6 ~ Week 7）

> **目标**：不相信任何主观猜测，建立严密的量化测试指标，用硬件性能计数器指导终极调优。

### Week 6：纳秒级时钟度量与 Google Benchmark 框架

#### 1. 前置底层原理学习
- **时钟源差异与开销**：对比 `std::chrono::high_resolution_clock`（系统调用或 VDSO）、`clock_gettime(CLOCK_MONOTONIC_RAW)`、与 x86 裸指令 `__rdtsc()` 的精度与执行周期。
- **死代码消除（Dead Code Elimination）**：理解现代编译器在开启 `-O3` 时如何将没有副作用的基准测试代码优化成空指令，掌握 `benchmark::DoNotOptimize` 原理。

#### 2. 每周硬核产出 (Milestones)
- **代码产出**：
  - 纳秒级延迟采样组件 `LatencyRecorder`：利用 `__rdtsc` 捕获单笔委托单（Add / Cancel / Cross）的周期耗时，并转换为纳秒。
  - 搭建 Google Benchmark 压测套件：横向对比 `NaiveOrderBook` vs `FlatOrderBook`。
  - 输出两套引擎的 P50、P90、P99、P99.9 延迟分位数对比直方图与吞吐量（Ops/sec）。
  - **度量纪律**：开发期在 WSL2 上自测；**正式数据在 T480s 度量机上采集**（插电源、固定 vCPU 数、预热后重复 ≥ 10 次取中位数并报告标准差），原始结果 CSV 存入 `docs/results/`。
- **架构草图**：
  - `docs/diagrams/benchmark_topology.png`：压测数据发生器、撮合内核、统计采样收集器的交互拓扑。

#### 3. 结对 Review & 研讨节点
- **代码审查 3.1**：审查基准测试的数据准备阶段是否预热（Warm-up）。排查测试数据是否在内存中连续存放，避免由于测试驱动本身造成额外的 Cache Miss。
- **启发式提问**：*“在测量一段只有 20 纳秒的代码时，`__rdtsc` 指令乱序执行会对测量结果带来什么误差？为什么工业级度量需要加 `_mm_lfence()` 序列化指令？”*

---

### Week 7：硬件性能计数器分析（T480s 度量机 · perf 与火焰图调优）

> 本周全部实验在 **T480s VMware Fusion Ubuntu VM（已开启 vPMC）** 上进行；若 Week 1 验证失败，则在 Plan B（Ubuntu Live USB 原生启动）上进行。WSL2 不支持硬件事件，不参与本周数据采集。

#### 1. 前置底层原理学习
- **CPU 性能监控单元（PMU, Performance Monitoring Unit）**：理解硬件性能寄存器如何无损统计底层指令周期。
- **PMU 虚拟化（vPMC）原理**：理解 Hypervisor 如何在 VM Entry / VM Exit 时保存与恢复客户机的性能计数器，以及为什么虚拟化环境下的计数只统计客户机上下文；Kaby Lake-R 每个逻辑核的通用计数器数量有限，事件过多时 `perf` 会时分复用（multiplexing，输出中出现百分比），需理解其对精度的影响。
- **关键性能指标定义**：
  - **IPC (Instructions Per Cycle)**：评估 CPU 执行效率的核心指标（低延迟目标通常 > 2.0）。
  - **L1-D Cache Miss Rate** 与 **LLC (Last Level Cache) Miss**。
  - **Branch Misprediction Rate**（目标控制在 1% 以下）。

#### 2. 每周硬核产出 (Milestones)
- **实操与报告产出**（在度量机上执行）：
  - 硬件事件计数（事件分两组跑，避免计数器复用带来的误差）：
    ```bash
    perf stat -r 10 -e cycles,instructions,branch-instructions,branch-misses ./benchmark_runner
    perf stat -r 10 -e cache-references,cache-misses,L1-dcache-loads,L1-dcache-load-misses ./benchmark_runner
    ```
  - 采样并生成火焰图：
    ```bash
    perf record -F 999 -g -- ./benchmark_runner
    perf script | stackcollapse-perf.pl | flamegraph.pl > docs/results/flamegraph_flat.svg
    ```
  - 对 `NaiveOrderBook` 与 `FlatOrderBook` 各生成一张火焰图，并截图放入论文。
  - 输出一份《体系结构量化对比报告》（包含两套引擎在 IPC、Cache Misses、分支失效率上的硬核实测数据，并在“实验环境”一节声明 VMware vPMC 虚拟化环境）。
- **架构草图**：
  - `docs/results/flamegraph_naive.svg` / `docs/results/flamegraph_flat.svg`：两套引擎的对比火焰图。

#### 3. 结对 Review & 研讨节点
- **性能瓶颈会诊 3.2**：对照 `perf report` 汇编级热点指令，定位撮合引擎耗时占比最大的 top 3 瓶颈，针对性实施微优化并验证优化收益。
- **启发式提问**：*“如果 `perf stat` 显示你的 IPC 只有 0.8，但 CPU 使用率是 100%，这通常意味着处理器在等什么？我们该优先改动哪部分数据排布？”*

---

## 阶段四：毕业论文成稿与答辩攻防（Week 8）

> **目标**：将工程成果与实测数据升华为高质量学术论文，准备答辩演示与技术攻防。

### Week 8：论文正文撰写、成果固化与答辩演练

#### 1. 论文核心章节骨架规划
- **第一章：绪论**（高频交易微观市场结构、L2/L3 深度行情特征、低延迟工程背景与挑战）。
- **第二章：系统相关理论与底层硬件体系结构**（现代 x86 CPU 缓存层级、虚拟内存与分页、内存对齐、流水线与分支预测）。
- **第三章：极速撮合引擎总体设计**（模块化解耦、SPSC 无锁环形流水线、内存池生命周期规划）。
- **第四章：关键数据结构与极致优化实现**（侵入式双向链表、扁平价格桶索引、定点数设计、CRTP 静态多态消除虚表）。
- **第五章：系统测试与性能量化分析**（环境配置、Google Benchmark 实测 P50-P99.9 分布、`perf` 硬件性能计数器横向对比、火焰图分析）。
- **第六章：总结与展望**。

#### 2. 每周硬核产出 (Milestones)
- **文档产出**：
  - 毕业论文完整初稿（含标准的数学公式、算法伪代码与实测图表）。
  - 答辩 PPT 初版（聚焦“问题背景 -> 硬件痛点 -> 优化方案 -> 真实压测数据”）。
  - 自动化一键构建与压测演示脚本（`scripts/run_benchmarks.sh`）。

#### 3. 结对 Review & 研讨节点
- **答辩攻防演练 4.1**：模拟答辩委员会专家的刁钻提问（防守 QDev 方向核心灵魂问题）：
  1. *“你的引擎号称达到了单笔处理亚微秒，请问你测的是纯撮合逻辑还是包含了网络传输？你是如何规避测试代码中时钟本身的开销的？”*
  2. *“为什么不用现成的 `std::pmr::monotonic_buffer_resource`，而要手写一个静态 Free-List 内存池？”*
  3. *“在实际行情跳变剧烈时，扁平价格桶数组会不会遇到内存占用过大或价格稀疏的问题？你是如何折中设计的？”*
  4. *“你的 PMU 数据是在虚拟机里测的，虚拟化会不会让结果失真？你凭什么认为结论可信？”*（参考答法：vPMC 只统计客户机上下文；对比实验在同一环境下进行，结论依赖的是相对提升比；多次重复并报告方差。）

---

## 核心交付产物与目录索引结构

整个项目演进过程中，我们将同步维护以下标准的工程目录：

```text
hft_matching_engine/
├── CMakeLists.txt              # 构建总控（C++20, 编译器优化标志）
├── plan/
│   ├── PROJECT_PLAN.md         # 本 8 周实施规划文档
│   └── ENVIRONMENT_SETUP.md    # 双环境配置指南（WSL2 开发机 + T480s 度量机）
├── include/
│   └── lob/
│       ├── common/             # Types, Concepts, 定点数定义
│       ├── memory/             # FixedBlockMemoryPool, Arena 实现
│       ├── queue/              # SPSC Lock-free Ring Buffer
│       ├── naive/              # 对比组: Naive STL OrderBook
│       └── core/               # 实验组: Flat OrderBook, IntrusiveList
├── src/                        # 核心撮合逻辑实现
├── tests/                      # 单元测试 (GTest / 自研测试套件)
├── benchmark/                  # 基准压测 (Google Benchmark, RDTSC 度量)
├── scripts/                    # perf 自动化脚本、火焰图生成工具
└── docs/                       # 架构图、实验数据对比图、毕业论文相关材料
    ├── diagrams/               # 架构草图
    └── results/                # 度量机采集的原始数据（CSV、perf 输出、火焰图 SVG、machine_info.txt）
```

---

*这份计划书将作为我们接下来 8 周结对编程与辅导的总指挥部。每完成一个 Milestone，我们将对照计划进行严谨的 Code Review 与系统度量！*
