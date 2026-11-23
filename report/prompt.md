# Lab4 任务提示词

本文按实验任务整理实现规格与复核提示词，路径以课程源码根目录为准；不是逐字聊天记录。模块一至三对应本次练习的三个 spec，另外两条用于接入 Lab2/3 和验收结果。

## 1. 接入 Lab2/3：只补旧实验缺口

```text
[PROMPT]
先对照 Lab4 新框架与我们 Lab2、Lab3 已完成的实现，补齐旧实验接入部分。只迁移缺失函数，不用旧文件整体替换新文件，保留新框架新增的接口和测试。

[RELY]
Lab4 已有 Page、内核地址换算、页分配接口和 Trap 保存布局。我们之前已经完成 page_init、Best-Fit、Trap 入口及恢复代码，但不同版本的头文件、导出符号和启动流程不完全相同。

[GUARANTEE]
内核能够完成物理内存初始化并进入 Lab4 后续流程。保留课程原版自检、评分脚本和 forkrets 入口，不添加替代测试绕过原测试。

[SPECIFICATION]
1. 核对新框架的内存边界、Page 描述符和虚实地址换算。只开放内核与描述符之后的可用物理页，不把保留区域放进空闲链表。
2. default_pmm.c 的文件名不代表算法。依据课程保留的 Best-Fit 自检接入实现，解决缺失头文件与导出符号不一致。
3. 沿用 Lab3 的寄存器恢复顺序，最后恢复 sp；保留 Lab4 新增的 forkrets，保证新线程能复用 __trapret。
4. 时钟中断继续重装下一次事件，但不要沿用 Lab3 的自动关机演示设置，也不要改变 Lab4 原有的 do_exit 占位行为。
```

## 2. 模块一：虚拟内存页操作

```text
[PROMPT]
以课程 Lab4 框架为基础补全 page_insert 和 page_remove。重点核对页表项、引用计数与 TLB 在每个分支是否一致。

[RELY]
框架提供 get_pte、pte_create、pte2page、page_ref_inc/dec、alloc_page、free_page 和 tlb_invalidate。页表采用 Sv39；当前内核线程共享启动页表。原来的页分配与页表自检必须保留。

[GUARANTEE]
page_insert 成功建立或更新映射，失败返回 -E_NO_MEM；page_remove 对不存在的映射和重复删除安全。不改测试输出条件，不让失败路径损坏原有映射或泄漏新分配的中间页表。

[SPECIFICATION]
1. 分别考虑原地址未映射、映射同页、映射不同页。先取得新引用，再处理旧引用；同页重插只更新权限，不能先把最后一个引用释放。
2. 删除映射时清空叶子项，使旧翻译失效，减少物理页引用，只有引用归零才释放数据页。不要随意释放仍可能被其他映射使用的中间表。
3. 阅读 get_pte 的失败分支。如果第一个中间表分配成功、第二个失败，要清理本次新建部分；不能修改已经存在的页表路径。
```

## 3. 模块二：进程创建与初始化

```text
[PROMPT]
完成 alloc_proc、proc_init、kernel_thread、do_fork、copy_thread、copy_mm。先画出“分配 PCB—申请栈—构造现场—登记 PID—唤醒”的顺序，再实现。解释 context.ra 与 tf->epc 分别服务于哪一步，不要只给一段能编译的代码。

[RELY]
框架已有 proc_struct、context、trapframe、setup_kstack、put_kstack、get_pid、hash_proc、find_proc 和 wakeup_proc。kernel_thread_entry 从 s0 取得函数地址，从 s1 取得参数；forkret 经 forkrets 复用 __trapret。

[GUARANTEE]
proc_init 结束时 current 仍为 idleproc，initproc 已就绪但尚未执行。do_fork 成功返回 PID，失败返回负错误码，不能在全局链表里留下半初始化的线程。

[SPECIFICATION]
1. PCB 全部清零后设置特殊初值，初始化链表结点和完整的名称数组。idleproc 的 PID 为 0，使用已有 bootstack；initproc 的 PID 为 1、父线程为 idleproc，使用独立的两页内核栈。
2. 将 trapframe 放在新栈顶部，返回值 a0 为 0。context.ra 指向 forkret，context.sp 指向新现场；tf->epc 指向 kernel_thread_entry。不要直接把 context.ra 设置成 init_main。
3. 按 RISC-V 状态位设置 SPP、SPIE 和 SIE，保证首次 sret 回到 S 模式；区分当前是否开中断和返回之后是否开中断。
4. 本次只有内核线程，copy_mm 保留接口且断言 current->mm 为 NULL，不假装完成用户地址空间复制。
5. 先完成资源与现场，再在中断保护下分配 PID、挂接结构和唤醒。PCB、内核栈、地址空间处理分别失败时，按已完成的阶段反向清理。
```

## 4. 模块三：进程调度与上下文切换

```text
[PROMPT]
完成 cpu_idle、schedule、proc_run 和 switch_to，分别说明它们负责“何时调度、选择谁、切换管理状态、交换寄存器”的哪一步。不要为了让 initproc 输出而硬编码直接调用 init_main。

[RELY]
proc_list 是循环双向链表，idleproc 不作为普通节点加入其中；PROC_RUNNABLE 表示可运行。struct context 的顺序是 ra、sp、s0 至 s11。局部中断保护接口会保存原开关状态。

[GUARANTEE]
可运行线程能够轮流获得执行机会；没有可运行普通线程时退回 idleproc。切换后被暂停的线程以后仍能从原调用位置继续，且原来的中断状态不会被破坏。

[SPECIFICATION]
1. 从当前线程的后继开始遍历，跳过表头和不可运行状态；处理当前是 idle、仅有当前线程可运行、普通线程全部不可运行的情况，不要死循环遍历。
2. schedule 清除 need_resched 并更新选中线程的运行计数；proc_run 在目标不同于 current 时才交换上下文。
3. 切换 current、satp 与上下文时保持中断保护。核对辅助函数使用的是 Sv32 还是 Sv39，不能把 Sv32 的模式位直接用于 RV64。
4. switch_to 严格按 context 字段偏移保存、恢复 ra、sp、s0 至 s11，再 ret。解释为什么它不等同于 Trap 保存所有通用寄存器。
5. 不增加本实验未要求的用户态进程、抢占式调度或退出资源回收实现；按原课程测试检查多个线程是否真正执行过。
```

## 5. 验收：区分编译、评分和正常启动

```text
[PROMPT]
对最终代码运行课程原版 make grade 和普通启动，整理与上次相同格式的报告。组员截图可以使用，但本机复测要留独立日志，不把不同环境的数值混写成同一次运行。

[RELY]
Lab4 原版评分由 PMM、Process Create、Schedule 三项组成，每项 10 分。普通 init_main 返回后会进入原版 do_exit 的 panic 占位逻辑。

[GUARANTEE]
原始压缩包、前面实验和系统配置保持不变。不得修改课程断言、制造 PASS 输出或把旧日志当成新测试。补充测试放在一次性副本，不进入提交源码。

[SPECIFICATION]
1. 先记录未完成模板的编译结果，再验证完成版。保留实际命令、标准输出、标准错误和退出码。30/30 不改写成 100/100。
2. 评分后单独运行正常启动，观察内存自检、initproc 信息和 Hello world；解释 process exit!! 是模板未完成退出机制，不声称它是正常关机。
3. 验证页表中途分配失败、创建线程内存不足、没有可运行普通线程三个边界；检查资源计数和全局链表，而不只检查返回值。
4. 报告写明三个模块、扩展问题、测试范围与尚未实现的 OS 机制。实际出现的错误和静态审查发现的风险分开记录，不虚构迭代或组员操作经历。
```
