# Lab6 任务提示词


## 1. 前序代码迁移与调度框架

```text
[PROMPT]
对照本组 Lab5 源码与 Lab6 原始框架，补齐前序实验接口，完成进程初始化、时钟事件和通用调度流程。保留 Lab6 增加的优先级和计时功能。

[RELY]
已有单核 RISC-V 内核、进程管理、调度类接口和运行队列。先比较新旧头文件、系统调用表、入口汇编与内核启动顺序，不能直接用整个 Lab5 目录覆盖 Lab6。

[GUARANTEE]
创建进程时不提前入队。只有就绪的普通进程进入运行队列，运行中的进程已出队。空闲线程不参与普通队列竞争。保持评分脚本、测试程序和编译规则原样。

[SPECIFICATION]
1. 迁移物理页分配、地址映射、内核栈切换、用户现场恢复、ELF 装载以及 fork、exit、wait 等功能，保留 Lab6 的 gettime 与 set_priority。
2. alloc_proc 初始化 rq、run_link、time_slice、lab6_run_pool、lab6_stride、lab6_priority；区分链表节点初始化和仅将内存清零。
3. IRQ_S_TIMER 重装定时器、递增 ticks，current 有效时调用 sched_class_proc_tick，不在异常处理中写死策略。
4. sched_init 先于 proc_init 执行；wakeup_proc 防止重复唤醒入队。schedule 在本地关中断保护下清除请求、按状态入队、选取并移除下一进程，必要时调用 proc_run。没有候选时运行 idleproc。
5. 检查用户态返回路径的 need_resched 判断，确认阻塞或退出进程不会被错误地放回运行队列。
```

## 2. Round Robin 时间片轮转

```text
[PROMPT]
在 kern/schedule/default_sched.c 中实现时间片轮转，通过 default_sched_class 提供五个标准接口。使用框架现有双向循环链表，不扫描全局进程表。

[RELY]
run_list 是队列哨兵，run_link 是进程的队列节点，MAX_TIME_SLICE 为 5。调度器负责调用 pick_next 后立即 dequeue。

[GUARANTEE]
队列成员数、进程 rq 和链表链接一致；空队列返回 NULL，出队后节点可再次使用，时间片计数不会减为负数。

[SPECIFICATION]
1. RR_init 初始化队列和最大时间片。RR_enqueue 先检查所属队列与节点，使用 list_add_before 将任务放在队尾。
2. 合法的剩余时间片应保留，非正值或超过上限时才重新分配。RR_dequeue 摘除并复位节点，更新 rq 和 proc_num。
3. RR_pick_next 使用 list_next 和 le2proc 返回队首，不能提前移除。RR_proc_tick 只消耗正的时间片，耗尽时设置 need_resched。
4. 测试空队列、三个任务轮流入队出队、保留剩余时间片和耗尽后再次 tick。运行原版评分，并记录 priority.c 在 RR 配置下的工作量分布。
```

## 3. Stride 比例调度

```text
[PROMPT]
在 kern/schedule/default_sched_stride.c 中实现基于斜堆的 Stride 调度，定义 stride_sched_class 并作为默认策略。用同一份用户程序对照 RR 和 Stride 的运行结果。

[RELY]
lab6_stride 与 lab6_priority 为 32 位无符号整数。斜堆根是当前累计进度最小的任务。比较器接收的是内嵌节点地址，使用 le2proc 取得 PCB。

[GUARANTEE]
空堆不解引用；每次选择只增加一次步长，紧接着移除被选中的堆顶。权重为零不除零，大权重时步长不能变成零。不得根据 PID、程序名或预期比例硬编码调度顺序。

[SPECIFICATION]
1. 初始化堆与时间片，维护进程所属队列、堆节点和队列长度；出队后复位堆节点。
2. 比较累计值时先做无符号减法，再按有符号差值判断先后，说明半计数范围约束。步长按 BIG_STRIDE 除以有效权重计算。
3. 每次 tick 更新当前进程的时间片和重调度标记。使用编译期选项对比两种策略，避免改动测试源码。
4. 检查首次选中早于子进程设置权重的情况；对完整且尚未用过首个节拍的时间片，允许按新权重重新计算预记步长，已经用过的历史不得重写。
5. 既运行原版 make grade，也检查不同权重下 priority.c 的原始 acc；另在独立副本中验证计数回绕、边界权重和长期选择比例。分别解释循环计数和调度次数的含义。
```

## 4. 拓展思考：优先级 RR 与多核

```text
[PROMPT]
如果将 RR 扩展为优先级 RR，为每个优先级设置独立 FIFO，同级按时间片轮转。明确升降级规则、等待老化与防止低优先级饥饿的测试。进一步扩展到多核时，设计每核运行队列，说明跨核唤醒、双队列加锁顺序、迁移期间的唯一归属和负载均衡条件；验证同一进程不会在两个 CPU 同时运行。
```
