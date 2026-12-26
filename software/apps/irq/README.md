# 用完成中断读取 VL53L0X 型号

[main.c](main.c) 是独立的 Zynq-7000 裸机应用。它从 `0xC0` 连读 3 个字节，通过中断获知传输结束，再打印型号和修订号。默认只读，型号应为 `0xEE`。这里的中断由 **FPGA I²C 控制器**产生，模块的 `GPIO1` 不用接线。

## 接入 GIC

1. 按[主指南](../../../README.md)搭好 AXI 连接。在 PS7 配置中启用 PL 到 PS 的中断输入 `IRQ_F2P`，把 IP 的 `irq` 接到其中一位。若已有其他中断源，用 `xlconcat` 合并并记录本 IP 的输入位置。
2. 重新生成 bitstream、XSA 和 standalone BSP。新建单独的空白 C 应用，加入本目录的 `main.c` 与 `irq_transfer.h`，使用 v2.0 的 `i2c_wyf` 驱动。不要同时编译测距示例的 `main.c`。本例独占 GIC 初始化，已有中断框架的工程只需注册回调。
3. 对照本次生成的 `xparameters.h` 核对下表。若宏名不同，在应用预处理器中定义左列名称。不要把 `xlconcat` 端口号直接当成 GIC 中断号。

| 应用宏 | 示例默认值 |
| --- | --- |
| `I2C_WYF_BASEADDR` | `XPAR_I2C_WYF_0_S00_AXI_BASEADDR` |
| `I2C_WYF_IRQ_ID` | `XPAR_FABRIC_I2C_WYF_0_IRQ_INTR` |
| `I2C_WYF_GIC_ID` | `XPAR_SCUGIC_0_DEVICE_ID` 或 `XPAR_SCUGIC_SINGLE_DEVICE_ID` |

GIC 采用高电平触发，`XScuGic_SetPriorityTriggerType` 的最后一个参数为 `0x01`。可查阅 [AMD SCUGIC API](https://xilinx.github.io/embeddedsw.github.io/scugic/doc/html/api/group__scugic__api.html) 与 [2022.2 版初始化示例](https://github.com/Xilinx/embeddedsw/blob/xilinx_v2022.2/XilinxProcessorIPLib/drivers/scugic/examples/xscugic_example.c)。

## 收发与错误处理

在 [irq_transfer.h](irq_transfer.h) 中，`transfer_irq` 先调用非阻塞启动函数，再打开中断。即使传输提前完成，挂起位也会保留。中断处理函数只清挂起位并通知前台，前台通过 `I2C_WYF_Finish` 读取结果。成功、拒答和线路故障都会触发完成中断。

```c
/* 已初始化 GIC，bus 指向对应的 IrqTransfer 上下文。 */
u8 id[3];
int rc = transfer_irq(bus, 0x29, 0xc0, NULL, id, sizeof id, 100U);
```

向确认支持连续写的目标发送多字节时，传入发送缓冲区并将接收指针设为 `NULL`，例如 `transfer_irq(bus, addr7, reg, tx, NULL, sizeof tx, 100U)`。一次只允许一笔未完成命令。前台示例按 1 ms 间隔等待软件标志，实际等待时间还包括中断和处理开销。

若返回 `I2C_WYF_POLL_TIMEOUT`，先检查 `STATUS` 与 `IRQ_PENDING`。已完成且仍挂起时，重点核对 GIC 中断号、触发类型和 PL 连线。仍忙时不要直接重发。等待超时会屏蔽中断，硬件可能仍在执行原命令。

[主机自检](../../../tests/firmware/test_driver.c) 覆盖同一回调与收发函数的提前完成、拒答和中断丢失。GIC 分发与板级接线需在实物上验收。
