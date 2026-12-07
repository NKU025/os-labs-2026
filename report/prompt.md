# Lab5 任务提示词

## 1. 基础接入与系统调用

```text
[PROMPT]
基于课程 Lab5 原始框架，结合组员提供的实现补齐基础设施，再完成系统调用和异常返回。沿用前次实验的接口，先核对新框架再迁移代码。

[RELY]
已有物理页分配、Sv39 页表、进程链表、context 和 trapframe。系统调用号使用 a0，参数使用 a1 至 a5，返回值写回 a0；这与 Linux 的约定不相同。

[GUARANTEE]
用户 ecall 能进入 S 态，保存和恢复现场后返回原指令的下一条。原课程 Makefile、用户测试和评分脚本保持不变。

[SPECIFICATION]
1. 按 Lab5 接口接入 Best-Fit、page_init、page_insert/page_remove、switch_to 和 schedule，保留新框架的用户态返回路径。
2. 区分 U 态进入和 S 态进入 Trap 的栈处理。恢复 sp 放在最后，返回内核时 sscratch 为零，返回用户时保留下一次进入内核所需的栈顶。
3. CAUSE_USER_ECALL 分支先把 epc 前移 4，再按调用号分发；未知调用返回错误。检查用户库的寄存器约束和返回值宽度，不读取不存在的可变参数。
4. 时钟中断重装事件并设置重调度标记。用户非法访问只终止相应用户进程；内核错误保留诊断信息。
```

## 2. ELF 装载与第一个用户进程

```text
[PROMPT]
完成 do_execve 和 load_icode，逐步说明旧地址空间、ELF 映像、新页表、用户栈和首次返回现场之间的关系。

[RELY]
程序以 ELF64 RISC-V 格式嵌入内核，框架提供 VMA、页分配和映射接口。用户也可能把待执行映像放在自己的地址空间里。

[GUARANTEE]
合法映像能够进入用户态；代码、数据和栈获得相应权限；无效参数及装载失败不会遗留半成品地址空间。

[SPECIFICATION]
1. 检查 ELF 标识、机器类型、程序头范围、段大小和地址溢出。每页先清零再复制文件数据，覆盖 BSS 和跨页情况。
2. 从 ELF 段标志生成 R/W/X 权限，用户页带 U；栈可读写而不可执行。入口必须属于可执行段。
3. 从用户空间 exec 时，先把必要参数和映像保存在内核，再释放旧地址空间，避免使用已经失效的指针。
4. 正确设置 satp 并刷新 TLB，执行 fence.i；设置 epc、用户 sp、SPP=0、SPIE=1，使 sret 首次进入 U 态。
5. 装载失败按已完成阶段释放页、页表和 mm，保留明确错误码。
```

## 3. fork 与地址空间复制

```text
[PROMPT]
完成 copy_mm、dup_mmap、copy_range 和 do_fork，采用基础实验要求的完整页复制。重点检查独立性和失败回收。

[RELY]
父进程已有 VMA 和多级页表；子进程需要自己的 PCB、内核栈及返回现场。基础实验不实现 COW。

[GUARANTEE]
父进程得到子 PID，子进程得到 0。普通 fork 的可写用户页不共享，内存不足时返回错误且不留下半初始化进程。

[SPECIFICATION]
1. 复制每个 VMA 和已有映射，保留页权限，分配独立物理页并复制内容。
2. 分清数据页和各级页表页的所有权；释放空页表时检查同一上级目录中是否仍有其他 VMA 使用的映射。
3. 先完成资源申请，再登记 PID、父子关系及就绪状态。每个失败点按相反顺序清理。
4. 测试子进程修改全局变量后父值不变、反复 fork/回收，以及数据页或中间页表分配失败。
```

## 4. 退出、等待、让出与终止

```text
[PROMPT]
完成 do_exit、do_wait、do_yield、do_kill，结合调度和 Trap 返回构成完整的用户进程生命周期。

[RELY]
框架区分 RUNNABLE、SLEEPING 和 ZOMBIE，使用父子链与等待标记，initproc 接管孤儿。

[GUARANTEE]
父进程能取得退出码并回收子进程；无效用户指针不会导致内核崩溃。进程全部退出后资源计数恢复。

[SPECIFICATION]
1. exit 先切换离开将被释放的用户页表，释放用户地址空间，记录退出码，唤醒父进程并交接子进程，然后调度。
2. wait 区分可回收僵尸、仍在运行的子进程和不存在的目标；最终回收 PCB、内核栈及链表登记。
3. 检查用户指针的范围、VMA 和实际 PTE 权限，不能只判断落在用户区间。
4. yield 设置调度请求；kill 标记退出并唤醒可中断等待，不允许杀死 idle/init。
5. 回收检查考虑 SLOB 缓存，不能只根据空闲整页数量误判。覆盖 waitkill、forktree 和非法指针路径。
```

## 5. 真实验证与双重 GDB

```text
[PROMPT]
完成构建、原版评分、普通启动和指导书要求的双重 GDB 跟踪，记录运行结果。

[RELY]
使用本机课程 RISC-V 工具链、QEMU 4.1.1，以及已有带调试符号的 QEMU 和宿主 GDB。原始源码与组员压缩包保留。

[GUARANTEE]
每个测试保存命令、输出和退出状态；同一次用户系统调用在来宾内核与宿主 QEMU 两层的执行记录能够相互对应。

[SPECIFICATION]
1. 运行原版 make grade，保留失败记录并修正实现，再重新评分；不调整测试断言或分数。
2. 普通启动观察 exit/wait 与资源回收，并区分最后的 initproc 保护性 panic 和用户程序测试失败。
3. 在隔离副本补测用户指针、页权限、fork 内存不足和用户 exec 映像保留。
4. 根据当前反汇编定位 getpid 的 ecall 与内核 sret。来宾 GDB 观察 pc、sp、a0、sepc、scause；宿主 GDB 观察 trans_ecall、riscv_cpu_do_interrupt、helper_sret。
5. 记录 U→S→U、epc 前移和返回值，区分 TCG 翻译阶段与运行时状态变更。保存对应的调试日志。
```
