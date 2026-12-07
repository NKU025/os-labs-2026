# Lab5 双重 GDB 调试记录

## 1. 目标与本次结果

跟踪 `hello` 中的一次 `getpid`：用户态 `ecall` → QEMU 异常处理 → ucore 系统调用 → `sret` → 用户态。两个 GDB 分别控制来宾 RISC-V 程序和宿主 QEMU 进程。

本次完整记录见 [来宾 GDB](logs/debug/guest.log)、[宿主 GDB](logs/debug/host.log)、[QEMU 输出](logs/debug/qemu.log)、[检查结果](logs/debug/results.json)。结果为 `PASS`。以下地址对应本次构建；重新链接后的地址以反汇编结果为准。

| 阶段 | 实际观测 |
| --- | --- |
| ecall 前 | pc=`0x800096`，a0=18，sp=`0x7fffffe0` |
| QEMU 接收异常前 | priv=0，exception_index=8 |
| QEMU 完成异常进入 | priv=1，sepc=`0x800096`，scause=8，pc=`0xffffffffc0200e08` |
| 来宾 sret 前 | pc=`0xffffffffc0200ed2`，sepc=`0x80009a`，a0=2 |
| helper_sret 返回 | priv=0，返回地址=`0x80009a` |
| 回到用户程序 | pc=`0x80009a`，sp=`0x7fffffe0`，a0=2 |

`ecall` 为 4 字节，内核将保存的 epc 加 4；因此返回 `0x80009a` 而不重复执行系统调用。PID 2 是本次 hello 进程的 PID。

## 2. 构建及定位

本次在独立副本 `.lab5-work/debug` 中执行 `make build-hello`，未改变正常启动的默认用户程序。工具链目录为 `/home/wyh/os-lab/tools/riscv-gcc-10.2.0/bin`。

```bash
make build-hello
riscv64-unknown-elf-objdump -d obj/__user_hello.out
riscv64-unknown-elf-objdump -d bin/kernel
```

在 `sys_getpid` 中找 `ecall`，在 `__trapret` 中找 `sret`。本次分别为 `0x800096`、`0xffffffffc0200ed2`。断点使用反汇编得到的机器指令地址。

## 3. 启动两个调试层

宿主 GDB 使用已有的本地工具目录，QEMU 使用已有带调试符号版本。下面以空闲端口 1235 举例；实际自动验证动态选择空闲端口，原始命令可在日志中查看。

```bash
LD_LIBRARY_PATH=/home/wyh/os-lab/tools/host-gdb-local/usr/lib/x86_64-linux-gnu \
/home/wyh/os-lab/tools/host-gdb-local/usr/bin/gdb -q -nx \
--data-directory=/home/wyh/os-lab/tools/host-gdb-local/usr/share/gdb
```

宿主 GDB 中：

```gdb
set pagination off
handle SIGPIPE nostop noprint pass
handle SIGUSR1 nostop noprint pass
file /home/wyh/os-lab/build/qemu-4.1.1-lab2-debug/riscv64-softmmu/qemu-system-riscv64
set args -machine virt -m 128 -nographic -bios default -serial file:/tmp/lab5-debug-qemu.log -monitor none -device loader,file=bin/ucore.img,addr=0x80200000 -S -gdb tcp:127.0.0.1:1235
break riscv_cpu_do_interrupt if ((RISCVCPU *)cs)->env.priv == 0 && ((RISCVCPU *)cs)->env.pc == 0x800096
break helper_sret if env->priv == 1 && env->sepc == 0x80009a
break trans_ecall if ctx->base.pc_next == 0x800096
disable 3
run
```

另一个终端在同一构建目录启动 RISC-V GDB：

```bash
riscv64-unknown-elf-gdb -q -nx bin/kernel
```

来宾 GDB 中：

```gdb
set pagination off
add-symbol-file obj/__user_hello.out
target remote 127.0.0.1:1235
break *0x800096
continue
info registers pc sp a0 a1
```

现在停在用户态 ecall 前。宿主 GDB 仍在执行 QEMU 的调试服务；两层都暂停会使来宾命令等待。

## 4. ecall 的翻译与异常进入

先在宿主 GDB 按 Ctrl+C，执行 `enable 3`、`continue`。在来宾 GDB 删除刚才的断点，然后 `si`。本次单步触发新的翻译块，宿主停在 `trans_ecall`：

```gdb
print/x ctx->base.pc_next
bt 4
list
disable 3
continue
```

调用链含 `decode_insn32 → decode_opc → riscv_tr_translate_insn`。`trans_ecall` 位于 QEMU 的 `target/riscv/insn_trans/trans_privileged.inc.c`，生成 U-ECALL 异常相关的 TCG 操作并结束当前翻译块。翻译阶段生成代码，不是此时就完成特权切换。已缓存的翻译块不一定再次经过翻译函数；这也是本次在第一次 ecall 前安排单步观察的原因。

随后宿主在 `riscv_cpu_do_interrupt` 停下：

```gdb
set $e = &((RISCVCPU *)cs)->env
print $e->priv
print/x $e->pc
print cs->exception_index
finish
print $e->priv
print/x $e->sepc
print/x $e->pc
print/x $e->scause
disable 1
continue
```

`priv` 从 0 变为 1，`sepc` 保存 ecall 地址，`scause=8`，PC 指向内核 Trap 入口。QEMU 在此模拟 RISC-V 硬件的异常进入，不负责 ucore 的 PID 查询逻辑。

来宾单步结束后执行：

```gdb
info registers pc sp sepc scause
tbreak *0xffffffffc0200ed2
continue
x/i $pc
info registers pc sp a0 sepc sstatus
```

本次来宾停在 `__alltraps+4` 时已执行入口第一条换栈指令，因此 PC 比异常向量多 4、sp 已是内核栈。这不表示跳过了整个 Trap 保存过程。到 sret 前，用户栈恢复，a0 已是内核返回的 PID 2，sepc 已前移 4。

## 5. sret 返回与 TCG 执行

来宾执行 `si`，宿主停在 `helper_sret`：

```gdb
print env->priv
print/x env->sepc
bt 4
set $e = env
finish
print $e->priv
print/x $e->mstatus
continue
```

本次 `helper_sret` 返回地址为 `8388762`（十六进制 `0x80009a`），`priv` 从 1 变回 0。调用栈包含 `code_gen_buffer → cpu_tb_exec → cpu_loop_exec_tb`，说明宿主正在执行生成的翻译代码。QEMU 的 `trans_sret` 会生成对 `helper_sret` 的调用；本次在 `helper_sret` 的运行阶段设置断点，观察其对特权状态和返回地址的处理。

来宾单步完成后：

```gdb
info registers pc sp a0
```

得到 pc=`0x80009a`、sp=`0x7fffffe0`、a0=2，完整闭环成立。

调试结束先在宿主 GDB 中 Ctrl+C、`kill`、`quit`，再退出来宾 GDB。不要按名称终止全部 QEMU，以免干扰其他实验。

## 6. 两类“翻译”的区别

TCG 指令翻译把 RISC-V 指令转为中间操作，再生成宿主指令；虚拟地址翻译根据页表/软件 TLB 得到物理地址。Lab2 观察的是地址转换，Lab5 此处观察的是系统调用指令和特权状态，两者不能混为一谈。

## 7. 调试中的问题与 AI 协作

- **两层互相等待。** 来宾停在 ecall 前时，宿主 GDB 显示 Continuing。先中断宿主、设置 QEMU 断点，再恢复宿主并让来宾单步，才能把同一条指令的两层行为对应起来。暂停宿主时来宾 GDB 等待返回是正常的。
- **翻译和执行不是同一时刻。** 在用户 ecall 前启用 `trans_ecall` 断点，再单步观察新翻译块；随后继续到 `riscv_cpu_do_interrupt`。这把“生成操作”和“改变 CPU 状态”分开了。sret 的运行栈中又出现了 `code_gen_buffer`，与前面的翻译过程相呼应。
- **双重 GDB 的自动控制。** 本机未安装 pexpect，因此采用 Python 标准库 subprocess/select 驱动两个 GDB，并复用已有宿主 GDB 与调试版 QEMU。

本次使用 Codex 辅助完成双重 GDB 调试，由 AI 在本机执行构建、断点定位和状态采集。根据反汇编结果设置断点，对照两层日志分析特权级、返回地址及寄存器变化，确认系统调用的进入与返回路径。调试任务规格见 [prompt.md 第 5 节](prompt.md#5-真实验证与双重-gdb)。
