# FPGA I²C Master · VL53L0X 激光测距 v2.0.11

[![RTL and driver tests](https://github.com/YufeiWang-cn/I2C-Simplified-Version/actions/workflows/test.yml/badge.svg?branch=main)](https://github.com/YufeiWang-cn/I2C-Simplified-Version/actions/workflows/test.yml)
[English](README.en.md) · [验证报告](docs/verification.md) · [PC 测距监视器](#实时曲线与导出) · [v2.0.11 更新说明](https://github.com/YufeiWang-cn/I2C-Simplified-Version/releases/tag/v2.0.11)

**Verilog** · **AXI4-Lite** · **PYNQ-Z1** · **C99** · **STSW-IMG005**

[上板指南](#接入开发板)　[四线接线图](#模块接线)　[下载与串口](#下载和串口验收)　[工程图集](docs/gallery.md)　[标靶校准](docs/calibration.md)

在 FPGA 上实现一个可复用的 I²C 主机，从读出芯片 ID 到在电脑上看到距离曲线。可以单独使用 Verilog，也可以把 IP 接到 Zynq 的 AXI4-Lite 总线上，运行裸机测距示例。

| 从这里开始 | 能做什么 |
| --- | --- |
| [主机与寄存器](#硬件结构) | 每次连续读写 1–16 字节，最高请求 400 kHz，支持完成中断、时钟拉伸、超时与总线清除 |
| [测距程序](#双传感器与滤波) | 单路或双独立总线，分开保存校准参数，输出原始距离与滤波距离 |
| [复现工程](#脚本建工程) | Tcl 创建 PYNQ-Z1 工程并可选导出 XSA，配套 Vitis 操作步骤、仿真与综合检查 |

**先看最短的读操作。** 处理器只需给出器件地址 `0x29` 和寄存器 `0xC0`，主机就会依次发出写地址、寄存器索引、重复起始和读地址。VL53L0X 复位后的型号 ID 应为 **`0xEE`**。

![读取型号 ID，在线上依次传输 0x52、0xC0、重复起始、0x53 和 0xEE，主机发出 NACK 后停止](docs/timing/read.svg)

**读图提示**　蓝线是 SCL，绿线是 SDA，紫色列是每个字节后的第 9 个时钟。图中的 `Sr` 让主机在同一笔事务内从写切换到读。最后的 `N` 由主机发出，表示只读一个字节，属于正常结束。

[目录导航](#目录导航) · [运行仿真](#运行仿真) · [总线时序](#总线时序) · [硬件结构](#硬件结构) · [寄存器表](#寄存器表) · [初始化与校准](#初始化与校准) · [旧版迁移](docs/migration.md)

## 目录导航

按使用场景选择入口。Vivado 和 Vitis 各自只需要下表中的一部分文件。

| 要做的事 | 从这里开始 |
| --- | --- |
| 只用 Verilog | [rtl](hardware/ip/i2c_wyf/rtl) 放独立主机，[rtl/axi](hardware/ip/i2c_wyf/rtl/axi) 放 AXI 包装层 |
| 在 Vivado 添加 IP | 将 [hardware/ip/i2c_wyf](hardware/ip/i2c_wyf) 加入 IP Repository。打包清单与 BSP 驱动在同一目录下 |
| 创建 PYNQ-Z1 工程 | [hardware/boards/pynq-z1](hardware/boards/pynq-z1) 包含建工程脚本与两路引脚约束 |
| 修改测距配置或尝试中断 | [测距程序](software/apps/ranging) 和 [中断示例](software/apps/irq) 是两个独立的 Vitis 应用 |
| 移植传感器 | [software/lib/vl53l0x](software/lib/vl53l0x) 提供设备操作、滤波和平台适配，[third_party](third_party/vl53l0x) 保留 ST 核心及许可 |
| 调试与验证 | [串口监视器](tools/monitor) · [自动化测试](tests) · [文档和图集](docs/gallery.md) |

### v2.0.11 更新要点

**复位后，CSV 里应该有几条测量？** 假设串口已经发完一条 `0,300,300`，下一条只发到 `0,300,3` 就切换到校准。旧版启动时的换行会让监视器多记一条 3 mm 的数据。新版校准程序先发 `!WYF_CAL`，监视器丢弃标记所在行的残片，保留已经换行的完整记录。

![模拟串口对照，旧版多记一条 3 mm，新版只保留完整的 300 mm 测量](docs/figures/uart-reset.svg)

| 使用场景 | 新版行为 |
| --- | --- |
| [停止后读末帧](docs/calibration.md#校准异常与测距恢复) | 按启动时的距离格式解码。模型中的 550 mm 整数帧在停止后切换小数模式，读回仍为 550 mm |
| 校准后重新测距 | 参考 SPAD 搜索、VHV、相位和标靶校准的内部结果不能当普通距离读取。重新启动测量，等就绪后取数 |
| 更换参考 SPAD | 数量或类型变化后先刷新参考校准，重做白靶偏移，再做灰靶串扰。保存的参数随新映射更新 |
| [检查激光脉冲周期](docs/calibration.md#自定义测距时序与信号限值) | 读取和设置使用同一范围。预测距支持 12、14、16、18 PCLK，最终测距支持 8、10、12、14 PCLK |

**从 v2.0.10 升级**　先导出 CSV，另存每颗模块的校准参数。同步替换 [ST 核心头文件和源文件](third_party/vl53l0x/core)、[测距库](software/lib/vl53l0x)、[应用](software/apps/ranging)和[监视器](tools/monitor)。合并 [board_config.h](software/apps/ranging/board_config.h) 与 [board_value.h](software/apps/ranging/board_value.h)，清理并重编库与 ELF，复位传感器后再运行。**只换网页无法识别旧校准程序已用换行结束的数字残行。** 采样行、参数行与 CSV 列不变。

硬件配置相同时可以沿用 v2.0.10 的比特流、XSA 和 BSP。IP 接口保持 `2.0`，封装修订号仍为 `8`。详见[迁移指南](docs/migration.md)和[验证报告](docs/verification.md#阶段一--错误回归)。

若项目根目录仍有 `examples/` 和 `component.xml`，使用的是[重构前的 v2.0（6403e2d）](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/6403e2daed8b03fa02626516d5ca14ce0f607a9a)，请先按[迁移表](docs/migration.md)更新路径。已使用 `hardware/` 和 `software/` 布局的工程无需迁移目录。

## 运行仿真

在仓库根目录执行以下命令。需要 Python 3.8+、GCC、Icarus Verilog 和 vvp，无需安装 Vivado 或接开发板。

```bash
# Ubuntu / Debian
sudo apt install python3 gcc iverilog
python3 tests/run.py
```

Windows 安装相同工具并加入 PATH 后，可运行 `py -3 tests/run.py`。只验证其中一层时，使用 `python3 tests/run.py --suite rtl` 或 `python3 tests/run.py --suite firmware`。

| 测试 | 检查内容 |
| --- | --- |
| [总线仿真](tests/hardware/i2c_tb.sv) | 模拟从机逐位检查地址和数据，在 10、75、100、125 MHz 下覆盖 ACK、各阶段拒答、重复起始、时钟拉伸、总线卡低、复位与恢复 |
| [连续收发](tests/hardware/burst_tb.sv) | 100 / 400 kHz、240 种跨界读写、合法边界、逐字节应答、中途复位、首次清除、卡低退出与接收数据保护 |
| [AXI 仿真](tests/hardware/axi_tb.sv) | 写地址与数据先后到达、字节使能、响应反压，越界与非对齐、收发窗口、完成中断与恢复 |
| [AXI 驱动](tests/firmware/test_driver.c) 与 [ST 平台层](tests/firmware/test_platform.c) | 检查寄存器访问、大端字节序、边界及首个总线错误 |
| [VL53L0X 集成测试](tests/firmware/test_sensor.c) | 实际运行 ST 核心，用[寄存器模型](tests/firmware/sensor_model.c)验证初始化、50 次采样校准、参数恢复、滤波、双路隔离、异常 NVM 与时序编码、无效样本和逐事务故障注入 |
| [示例程序回归](tests/firmware/test_ranging_app.c) | 用白靶程序打印的配置重新编译灰靶程序，再用最终参数启动双路测距。生成串口记录，供[浏览器测试](tests/monitor/browser.test.cjs)核对 CSV |
| [时序图校验](tests/hardware/timing.py) | 解码仿真引脚记录，逐一核对字节、应答和四张 SVG |
| [AXI 示例](hardware/ip/i2c_wyf/example_designs/bfm_design/i2c_wyf_v2_0_tb.v) | 使用同一套 IP 源码做读写回环，注入未知位确认比较器能报错 |

```bash
python3 tests/run.py --vcd             # 用 GTKWave 打开 build/i2c.vcd
python3 tests/run.py --update-figures  # 根据默认配置的最新波形重绘四张图
yosys -s tests/hardware/synth.ys       # 可选，检查 7 系列综合结果和两个 IOBUF
```

[完整验证步骤](docs/verification.md)还包括 C 运行时检查、Vivado 示例脚本、无界面浏览器和文档链接检查。

## 总线时序

![单主机、两路上拉和多个不同地址的设备共享一条总线](docs/figures/bus.svg)

本 IP 支持单主机、7 位寻址、8 位寄存器索引和 1–16 字节连续读写。目标器件须支持连续地址访问。地址不同的从机可以共享一条总线。本例用两条独立总线连接两颗同地址的 VL53L0X。没有实现多主仲裁。

<details>
<summary><strong>从起始信号读到第 9 拍，查看局部时序</strong></summary>

![起始、停止、数据有效窗口和 ACK 或 NACK 示意，非等比例波形](docs/figures/protocol.svg)

</details>

### 为什么地址会从 0x29 变成 0x52 和 0x53？

软件传入 **7 位地址**。硬件把地址左移一位，最低位填读写方向。每个字节从最高位开始传输。

| 操作 | 线上字节 | 应答方 |
| --- | --- | --- |
| 设置寄存器索引 | `0x52` = `(0x29 << 1) \| 0`，再发 `0xC0` | 从机分别拉低 SDA 应答 |
| 重复起始后读 | `0x53` = `(0x29 << 1) \| 1` | 从机应答，随后发送 `0xEE` |
| 结束单字节读 | 主机第 9 拍释放 SDA，再发 STOP | 主机发 NACK，不置错误位 |

[ST 数据手册 §4.2 表 5](https://www.st.com/resource/en/datasheet/vl53l0x.pdf) 给出了复位后的参考值。首次上板建议先核对 `0xC0 → 0xEE`，再运行测距示例。

### 写入启动命令

向 `SYSRANGE_START`（`0x00`）写 `0x01`。与读操作相比，第三个字节直接由主机发送，三个字节都要等从机应答。

![启动单次测量，主机依次写 0x52、0x00、0x01，每字节后从机 ACK，随后 STOP](docs/timing/write.svg)

- **S / Sr**　SCL 为高时，SDA 从高变低。两次起始之间没有 STOP，就构成重复起始。
- **A / N**　发送方在第 9 拍释放 SDA。接收方拉低代表 ACK，保持高代表 NACK。若地址、索引或写数据被从机拒绝，主机会尝试发 STOP 并报告错误。
- **P**　SCL 为高时，SDA 从低变高。普通数据位只在 SCL 低时切换，高电平期间保持稳定。详见 [NXP UM10204 §3.1 与表 11](https://www.nxp.com/docs/en/user-guide/UM10204.pdf)（[NXP 中国站](https://www.nxp.com.cn/docs/en/user-guide/UM10204.pdf)）。

本节四张深色引脚波形均由**当前 RTL 数字仿真**生成，时间轴取自 `scl`、`sda` 的边沿。默认 `CLK_HZ = 125000000`、`I2C_HZ = 100000`，半周期向上取整为 625 个输入周期。理想上拉下还需两拍同步 SCL，实得约 **99.84 kHz**。实际硬件的上升沿、布线和时钟拉伸会影响速率。

### 用一次连续读取回距离

[ST 平台层](software/lib/vl53l0x/vl53l0x_platform.c) 从 `0x14` 连读 12 字节至 `0x1F`。前 11 个数据字节后由主机应答，最后一个字节后发 NACK。末两字节 D10、D11 按大端组合，图中 `0x01 0x2C` 即 **300 mm**。样本来自仿真从机，应用还要检查 ST 的 `RangeStatus`。

![从结果寄存器连续读取 12 字节，最终两个字节组成 300 mm](docs/timing/burst.svg)

按每个字节含应答位的 9 拍计算，分 12 次独立读需要 `12 × 4 × 9 = 432` 拍，连续读取只需 `(3 + 12) × 9 = 135` 拍，**减少 68.75% 的 SCL 脉冲**。这个比例只针对该结果块的传输，传感器测量时间另计。详见 [ST 数据手册 §4](https://www.st.com/resource/en/datasheet/vl53l0x.pdf#page=17)。

### SDA 被拉低时如何恢复

仅在确认独占总线后调用 `I2C_WYF_Recover(base, polls)`。两线空闲时直接完成，不产生脉冲。若 SCL 已释放、SDA 仍低，主机保持 SDA 释放，**完整发出 9 个恢复时钟**。第 9 拍 SDA 为高时再产生 STOP，并等待总线空闲。STOP 所需的 SCL 上升沿单独计数。SDA 仍低时报告 `LINE_ERROR`，SCL 持续低则报告 `BUS_TIMEOUT`。参见 [NXP UM10204 §3.1.16](https://www.nxp.com/docs/en/user-guide/UM10204.pdf#page=19)。

![读取 0x40 时主机复位，恢复期间 SDA 先高后低，发满 9 个时钟后再生成 STOP](docs/timing/clear.svg)

**为什么要发满 9 拍？** 图中从机正在发送 `0x40`。主机复位后，第 1 个恢复时钟读到的高电平是数据位 `1`，下一位又变为 `0`。若立即发 STOP，从机仍可能拉低 SDA。发满 9 拍后，本例第一次清除就能完成，`STATUS=0x02`。

应用仅在首次读型号 ID 遇到硬件总线超时或线路错误时尝试一次清除和重读。写操作出错时，从机可能已经接收了部分数据，程序不会自动重放。若仍失败，请先检查接线，再按模块规格复位。

## 硬件结构

![AXI4-Lite 寄存器层根据完成状态、确认位和使能位产生 IRQ。主机核心负责检查地址范围并驱动开漏端口](docs/figures/core.svg)

[AXI 包装层](hardware/ip/i2c_wyf/rtl/axi) 把软件命令交给 [i2c_master](hardware/ip/i2c_wyf/rtl/i2c_master.v)。[divider](hardware/ip/i2c_wyf/rtl/divider.v) 产生使能脉冲，所有寄存器使用同一时钟。[i2c_burst_top](hardware/ip/i2c_wyf/rtl/i2c_burst_top.v) 只拉低或释放总线，并对两个输入各做两级同步，因此主机能等待从机释放 SCL。

主机回传接收数据与状态。**完成中断由 AXI 层生成**。`DONE` 置位且尚未确认时，`IRQ_PENDING` 为 1。只有开启 `IRQ_ENABLE`，引脚 `irq` 才输出高电平。

**只用 Verilog 时**，从 [rtl](hardware/ip/i2c_wyf/rtl) 加入 `divider.v`、`i2c_master.v` 和 `i2c_burst_top.v`，以 `i2c_burst_top` 为入口。同步释放复位，空闲时用 `en` 上升沿锁存参数。`length` 填 1–16，128 位数据总线的低 8 位存第一个字节，`recover=1` 选择总线清除。`status[4:0]` 对应[寄存器表](#寄存器表)。使用单字节兼容接口时再加入 [top.v](hardware/ip/i2c_wyf/rtl/top.v)。`top` 固定传输一个字节，将线路错误和总线超时合并到 bit 3。其他板卡可从 [XDC 模板](hardware/ip/i2c_wyf/constraints/i2c_wyf_v2_0.xdc) 开始填写。

**连续访问的边界**　寄存器索引为 8 位。普通读写需满足 `1 ≤ length ≤ 16` 且 `reg_addr + length ≤ 256`。从 `0xF0` 读 16 字节或从 `0xFF` 写 1 字节合法。从 `0xFF` 读写 2 字节会被拒绝，三种入口均不会在总线上发出 START。

| 调用入口 | 跨界请求的结果 |
| --- | --- |
| [独立 RTL](hardware/ip/i2c_wyf/rtl/i2c_master.v) | 接收请求时置 `DONE + LINE_ERROR`（`0x12`），保持 IDLE，上次 RX 不变。总线清除命令不检查寄存器范围 |
| [AXI4-Lite](hardware/ip/i2c_wyf/rtl/axi/i2c_wyf_v2_0_S00_AXI.v) | 写入启动命令时返回 `SLVERR`，不提交事务 |
| [C 驱动](hardware/ip/i2c_wyf/drivers/i2c_wyf_v2_0/src/i2c_wyf.c) | 返回 `I2C_WYF_INVALID`，不启动控制器 |

<details>
<summary><strong>展开对照写入与读取的状态机</strong></summary>

![左右对照单字节写和读。读操作多出重复起始、读地址和主机 NACK](docs/figures/transactions.svg)

`ACK` 状态检查从机应答，`RX_REPLY` 状态由主机应答或结束读取。判断故障应看 `STATUS` 的错误位。

</details>

## 接入开发板

**目标**　在 PYNQ-Z1 上用 ARM 裸机程序驱动 PL 里的 I²C 主机，通过同一根 Micro USB 数据线下载程序并查看毫米读数。

[接线](#模块接线) → [建工程](#创建硬件工程) → [配置 IP](#配置与连接自定义-ip) → [导出 XSA](#生成比特流与导出硬件) → [编译 ELF](#创建裸机应用) → [下载与验收](#下载和串口验收) · [遇到问题](#上板排查)

仓库提供已封装的 Vivado IP、驱动和示例源码。下面用 **Vivado + Vitis Classic 2022.2** 从空工程搭建，建议两者版本一致。准备好 Zynq-7000 器件支持、JTAG 驱动、PYNQ-Z1、数据线、四根跳线和一块电气规格明确的 VL53L0X 模块。裸机调试无需启动 PYNQ Linux。

> **工程依据**　旧工程的 JTAG 下载日志标识为 PYNQ-Z1，器件为 `xc7z020clg400-1`。以下引脚、UART 和时钟取自该工程，开发板修订版及传感器转接板型号未记录。新版已做 RTL 仿真与软件模型测试，尚未在这套实物上复测。

### 模块接线

**先断电，核对模块 VIN 和 I/O 两项规格。** 仅当模块支持 3.3 V 供电且总线端兼容 3.3 V 时，才可按下图直连。图中按信号排列，实际针脚顺序以丝印为准。

![PYNQ-Z1 与兼容 3.3 V 的 VL53L0X 模块四线接法。3V3 接 VIN，D8 接 SCL，D9 接 SDA，GND 共地](docs/figures/wiring.svg)

| PYNQ-Z1 连接点 | Zynq 封装脚 | 模块 | 检查项 |
| --- | --- | --- | --- |
| Arduino 数字口 **D8** | `V17` | `SCL` | 双向开漏时钟，可读取拉伸 |
| Arduino 数字口 **D9** | `V18` | `SDA` | 双向开漏数据 |
| `3V3` | — | `VIN` | 仅限明确支持 3.3 V 输入的模块 |
| `GND` | — | `GND` | 必须共地 |

- **找准 8 和 9。** [PYNQ-Z1 官方约束](https://github.com/Xilinx/PYNQ/blob/v3.0.1/boards/Pynq-Z1/base/vivado/constraints/base.xdc#L96-L103) 把 V17、V18 映射到 Arduino 数字口 8、9。排针上另标 `SCL`、`SDA` 的位置是另一组引脚，使用本例约束时请接 D8、D9。
- **确认两路上拉。** SCL 和 SDA 各需上拉，先查模块是否已带上拉或电平转换。PL 侧上拉到 3.3 V，禁止接入 5 V 逻辑。电平不匹配时加双向 I²C 电平转换器，两侧分别上拉到各自电源域。裸芯片请按 [ST 数据手册 §2.4](https://www.st.com/resource/en/datasheet/vl53l0x.pdf#page=5) 设计供电和接口。
- **释放复位。** `XSHUT` 低有效。若模块已有合适上拉可不外接，否则按模块说明将它拉到传感器允许的高电平，不能浮空。示例用轮询，`GPIO1` 可不接。
- **准备下载。** 断电时将 `JP4` 设为 JTAG，`JP2` 保持断开以使用级联 JTAG，`JP5` 按实际供电来源选择。用数据线连接电脑与 `J14`（USB-JTAG/UART）。板卡手册提供[跳线图](https://digilent.com/reference/_media/reference/programmable-logic/pynq-z1/pynq-rm.pdf#page=7)、[级联 JTAG 模式](https://digilent.com/reference/_media/reference/programmable-logic/pynq-z1/pynq-rm.pdf#page=8)和 [J14 串口说明](https://digilent.com/reference/_media/reference/programmable-logic/pynq-z1/pynq-rm.pdf#page=9)。

**双路可选。** 第二颗模块的 SCL 接 D10（T16），SDA 接 D11（R17），另接供电和地。两路都要核对上拉，避免与已有扩展板冲突。两颗器件都使用默认地址 `0x29`，信号线相互独立。约束见 [second.xdc](hardware/boards/pynq-z1/second.xdc)。

### 脚本建工程

先给 Vivado 安装 [PYNQ-Z1 板卡文件](https://github.com/cathalmccabe/pynq-z1_board_files)，确认 Boards 列表可选 PYNQ-Z1。打开 Vivado 命令环境，在仓库根目录任选一条命令。第一次上板建议先用 100 kHz 和单路。

```bash
vivado -mode batch -source hardware/boards/pynq-z1/create_project.tcl -tclargs project 100000 1
vivado -mode batch -source hardware/boards/pynq-z1/create_project.tcl -tclargs build 400000 2 build/tof_dual
```

[脚本](hardware/boards/pynq-z1/create_project.tcl) 参数依次是动作、SCL 频率（1000–400000 Hz）、总线数（1 或 2）和可选的新输出目录。默认目录为 `build/pynq_z1_<频率>_<总线数>`，已有目录不会被覆盖。

- `project` 创建 `tof.xpr`、BD、顶层和约束。打开工程复核接线后，从[生成比特流](#生成比特流与导出硬件)继续，跳过已完成的建顶层与添加约束步骤。
- `build` 继续综合、实现并生成比特流。脚本要求 FCLK0 约束为 100 MHz，检查 PL 触发器时钟覆盖、建立和保持时间路径及负裕量，通过后才导出含比特流的 `tof.xsa`。两路基地址分别为 `0x43C00000` 和 `0x43C10000`。
- 下载前核对 `io.rpt`、`clocks.rpt`、`coverage.rpt`、`timing.rpt` 和 `drc.rpt`。重点排查无时钟端点、未约束路径及 DRC 违规。触发器数量检查只覆盖 `FD*` 单元。检查通过后从[创建裸机应用](#创建裸机应用)继续。
- 以下是手工搭建步骤，也可用来核对脚本结果。当前 [Tcl 测试](tests/hardware/vivado_smoke.tcl) 使用模拟命令，Vivado 实际实现与 Vitis 下载仍需本机验证。

### 创建硬件工程

1. **Create Project → RTL Project**，勾选 *Do not specify sources at this time*，在 **Boards** 选 PYNQ-Z1。没有此项时，可按 [PYNQ-Z1 board files 说明](https://github.com/cathalmccabe/pynq-z1_board_files) 安装板卡文件后重启 Vivado。若在 **Parts** 里直接选 `xc7z020clg400-1`，还需导入匹配的 PS 预设，尤其是 DDR、PS 输入时钟和 MIO。
2. **IP Integrator → Create Block Design**，命名 `design_1`。用 **Add IP** 加入 `ZYNQ7 Processing System`，运行 **Run Block Automation**，应用板卡预设，确认 `DDR`、`FIXED_IO` 已引出。
3. 双击 PS，按下表检查。保留板卡预设的 DDR 时序。旧工程的 PS 输入时钟为 50 MHz，**提供给本 IP 的 FCLK_CLK0 为 100 MHz**。可参考 [AMD 处理系统搭建流程](https://xilinx.github.io/Embedded-Design-Tutorials/docs/2022.2/build/html/docs/Introduction/Zynq7000-EDT/2-using-zynq.html)，其中示例板的跳线和引脚请换成本板配置。

| PS7 配置页 | 本例设置 |
| --- | --- |
| Peripheral I/O Pins / MIO Configuration | `UART 0`，`MIO 14` 为 RX、`MIO 15` 为 TX，波特率 115200 |
| PS-PL Configuration | 启用 `M_AXI_GP0` 和 `FCLK_RESET0_N`，无需启用 PS 自带的 I²C |
| Clock Configuration → PL Fabric Clocks | 启用 `FCLK_CLK0`，请求 100 MHz，确认实际输出频率 |

### 配置与连接自定义 IP

1. 在 **Settings → IP → Repository** 添加 **`hardware/ip/i2c_wyf`**，确认该目录下有 [component.xml](hardware/ip/i2c_wyf/component.xml)，刷新 IP Catalog。回到 BD，添加 `xilinx.com:user:i2c_wyf:2.0`。旧工程先在 **Report IP Status** 中升级 IP 并重新生成输出产品。
2. 双击 `i2c_wyf_0`，在 **I2C controller** 页将 `CLK_HZ` 从默认的 `125000000` 改为 **`100000000`**，`I2C_HZ` 设 **`100000`**。前者应等于 `s00_axi_aclk` 的实际频率，支持 10–250 MHz，后者支持 1–400 kHz。高速配置前先核对从机规格和实测上升时间。AXI 数据宽度 32 位、本地地址宽度 12 位，保持默认。
3. 运行 **Run Connection Automation**，选择 `i2c_wyf_0/S00_AXI`，主端选择 `processing_system7_0/M_AXI_GP0`，时钟选 `FCLK_CLK0`。允许工具插入 AXI Interconnect 或 SmartConnect，以及 Processor System Reset。

![PS 的 GP0 经过 AXI 互连访问 i2c_wyf。100 MHz 时钟同时驱动 AXI 与复位模块](docs/figures/vivado.svg)

| 端口 | 应接到 |
| --- | --- |
| `M_AXI_GP0_ACLK`、互连各 ACLK、`s00_axi_aclk`、`slowest_sync_clk` | 同一根 `FCLK_CLK0` |
| 复位模块 `ext_reset_in` | `FCLK_RESET0_N`，检查外部复位极性为低有效 |
| IP 的 `s00_axi_aresetn` | 复位模块 `peripheral_aresetn`，互连复位保留自动生成的连接 |
| `scl`、`sda` | 分别右键 **Make External**，选中外部端口按 F2 改名为 `scl`、`sda`，方向均为 `inout` |
| `irq` | 启用 PS7 的 Fabric Interrupts → IRQ_F2P，经过 xlconcat 接入。每路 IP 占一个输入，触发方式为高电平。仅轮询时可留空 |
| `state[7:0]`、`data_rd[7:0]` | 可留空或在 PL 内接 ILA。无需引到板外 |

双路时添加第二个 IP，复用相同时钟与复位，连接独立的 AXI 互连主端口和 `xlconcat/In1`，外部引脚命名为 `scl_1`、`sda_1`，另加载 [第二路 XDC](hardware/boards/pynq-z1/second.xdc)。

打开 **Address Editor → Assign All**，为每个实例分配独立的 4 KiB 窗口，记录分配给 `i2c_wyf_0/S00_AXI` 的起始地址。旧工程是 `0x43C00000`，新工程以本次分配结果为准。它与传感器的 I²C 地址 `0x29` 分属两个地址空间。

### 生成比特流与导出硬件

1. **Validate Design**（F6），检查时钟、复位和地址映射。保存 BD，在 Sources 中右键 `design_1.bd`，执行 **Create HDL Wrapper → Let Vivado manage wrapper and auto-update**，确认 `design_1_wrapper` 为顶层。
2. **Add Sources → Add or create constraints**，加入 [PYNQ-Z1 专用约束](hardware/boards/pynq-z1/i2c.xdc)。文件的有效内容如下，已加入文件就无需再粘贴一次。

   ```tcl
   set_property -dict {PACKAGE_PIN V17 IOSTANDARD LVCMOS33} [get_ports {scl}]
   set_property -dict {PACKAGE_PIN V18 IOSTANDARD LVCMOS33} [get_ports {sda}]
   ```

3. **Run Synthesis → Run Implementation**。在实现结果中用 **Report I/O** 核对端口名、方向、封装脚和 `LVCMOS33`。若端口仍叫 `scl_0`、`sda_0`，先统一命名。检查 DRC 和 Timing Summary，解决未约束端口或时序违例后执行 **Generate Bitstream**。
4. **File → Export → Export Hardware**，选择固定硬件平台并勾选 **Include bitstream**，导出 `design_1_wrapper.xsa`。Vitis 需要这份包含当前比特流的 XSA。旧 SDK 工程的 HDF 不适用于这一步。参见 [AMD 的 GP 端口与硬件导出示例](https://xilinx.github.io/Embedded-Design-Tutorials/docs/2022.2/build/html/docs/Introduction/Zynq7000-EDT/5-using-gp-port-zynq.html)。

### 创建裸机应用

1. 打开 **Vitis Classic → File → New → Platform Project**。命名 `pynq_i2c`，选 **Create from hardware specification (XSA)**，导入刚导出的文件。OS 选 `standalone`，处理器选 `ps7_cortexa9_0`，保留生成启动组件的选项。
2. 打开平台的 `platform.spr`，选**应用使用的 standalone 域**，进入 **Board Support Package → Modify BSP Settings**，将 `stdin` 和 `stdout` 都设为 `ps7_uart_0`。保存并 **Build Project**。可参考 [AMD BSP 配置](https://docs.amd.com/r/2022.2-English/ug1400-vitis-embedded/Board-Support-Package-Settings-Page)。
3. 在生成的 `xparameters.h` 中查找 `I2C_WYF`。核对 `XPAR_I2C_WYF_0_S00_AXI_BASEADDR` 与 Address Editor 一致。若实例名不同，在应用预处理器的 **Defined symbols** 中定义 `I2C_WYF_BASEADDR=实际宏名`，或填入已核对的数值，例如 `I2C_WYF_BASEADDR=0x43C00000U`。不要手改会重新生成的 BSP 头文件。
4. **File → New → Application Project**，选择 `pynq_i2c` 平台及刚才的域，命名 `tof_demo`，模板选 **Empty Application (C)**。在应用的 `src` 上右键 **Import → General → File System**，只导入下表所列源码和头文件。保留一个 `main()`。

| 来源 | 参加编译的文件 | 头文件目录 |
| --- | --- | --- |
| [测距应用](software/apps/ranging) | `main.c`，同目录保留 `board_config.h` 和 `board_value.h` | `software/apps/ranging` |
| [传感器库](software/lib/vl53l0x) | `vl53l0x.c`、`vl53l0x_filter.c`、`vl53l0x_compat.c`、`vl53l0x_platform.c` | `software/lib/vl53l0x` 下的全部头文件 |
| [ST API 1.0.2](third_party/vl53l0x) | `third_party/vl53l0x/core/src` 下全部 5 个 `.c` | `third_party/vl53l0x/core/inc` |
| [AXI 驱动](hardware/ip/i2c_wyf/drivers/i2c_wyf_v2_0/src) | BSP 已包含驱动时跳过。否则加入 `i2c_wyf.c` | 同目录的 `i2c_wyf.h` |

在 **Properties → C/C++ Build → Settings → ARM v7 gcc compiler** 中配置以下选项，然后 **Build Project**，确认生成 `Debug/tof_demo.elf` 或 `Release/tof_demo.elf`。

- **Directories**　把头文件实际所在的目录加入 `-I`。可直接指向上表的目录，或指向已复制到应用的目录。不要导入 `tests/firmware/stubs` 的模拟 BSP。
- **Miscellaneous**　使用 `-std=gnu99`，ST 源码用到了 GNU 宏扩展。
- **Symbols**　ST 默认按 1.8 V I/O 配置。只有确认**传感器侧**使用 2.8 V I/O 时，才对整个应用定义 `USE_I2C_2V8`，确保 `vl53l0x_api.c` 也能看到。不能只根据 VIN 选择此宏。
- **首次运行**　保留 [board_config.h](software/apps/ranging/board_config.h) 的 `WYF_RANGE`，不定义 `WYF_PROFILE`。首次参考校准自动执行，暂时无需白靶或灰靶。

### 双传感器与滤波

默认程序只启用一路。在双路 XSA 和 BSP 中核对两个基地址后，在 [board_config.h](software/apps/ranging/board_config.h) 删去下列定义前的 `//`，或在应用的预处理器设置中定义同名宏。**不要在单路工程中手填第二个地址试探设备。**

```c
#define WYF_SECOND_BASEADDR XPAR_I2C_WYF_1_S00_AXI_BASEADDR
```

程序按 0、1 的顺序测量，两颗传感器分别保存校准参数、滤波历史和故障信息。某一路初始化失败或通信中断，该路停止，另一路仍可运行。`WYF_PROFILE` 与 `WYF_SECOND_PROFILE` 须分别标定。两路都使用默认地址，不需要用 XSHUT 重设地址。

无效样本不参与滤波。每路独立计数，连续 1–4 次无效保留历史，连续 5 次无效则清空该路历史。下一次有效测量从当前距离开始，避免目标离开再返回时显示旧距离。阈值按采样次数计算，与滤波窗口大小无关。

| 配置宏 | 默认值与选择 |
| --- | --- |
| `WYF_SAMPLE_GAP_MS` | 每轮结束后等待，默认 100 ms，可填 0–4294967。0 表示不等待。支持整数常量表达式，例如 `50+50`。实际周期还包括测量、总线和串口耗时 |
| `WYF_FILTER_MODE` | 默认 `VL53L0X_FILTER_MEDIAN`，也可用相同前缀的 `OFF`、`MEAN`、`EMA` 或 `KALMAN` |
| `WYF_FILTER_WINDOW` | 默认 5，范围 1–15，中值窗口需为奇数。均值窗口可为偶数。编译期按 C 表达式检查取值范围 |
| `WYF_EMA_PERMILLE` | 默认为 250，即指数平均中新样本的权重为 0.25 |
| `WYF_KALMAN_Q_MM2`、`WYF_KALMAN_R_MM2` | 默认 4 和 25 mm²，分别表示每次更新的过程噪声与观测噪声方差 |

**配置提示**　直接将 `WYF_MODE` 设为 `WYF_RANGE`、`WYF_OFFSET` 或 `WYF_XTALK`。请勿用滤波枚举控制工作模式。出现 `WYF_MODE_mismatch` 时检查模式定义。中值窗口的奇偶性由滤波器在启动时检查。

数值宏需要使用预处理器能计算的整数常量表达式，支持上表的五种滤波枚举。请先把 `sizeof`、C 类型转换或其他枚举换成等效的整数常量。编译期同时检查 C 实际值和宽位计算结果。例如 `(5000000U*1000U)/5000000U` 在 32 位运算中会得到 141 而非 1000，现在会被拒绝。乘法前加宽写成 `(5000000ULL*1000U)/5000000U`。涉及固定位宽时优先用 `UINT32_MAX >> 30`。组合掩码或非 GCC 工具链请显式写出 `UINT32_MAX`，详见[迁移指南](docs/migration.md)。两种计算若都已溢出，检查仍可能无法发现，请保留足够位宽。

### 下载和串口验收

1. **上电检查。** 确认模块已冷启动，XSHUT 为高。接好 `J14` 并上电，在设备管理器的“端口”里找出 USB Serial Port 对应的 COM 号。在串口工具或 Vitis Serial Terminal 里选此端口，设为 **115200、8 数据位、无校验、1 停止位、无流控**，先打开串口。
2. **下载运行。** 在应用上右键 **Run As → Launch on Hardware**（单应用）。选择板载 JTAG 和 Cortex-A9 #0。第一次在 **Run Configurations → Target Setup** 中核对使用当前 XSA 的比特流并启用 **Program FPGA**，由同平台 FSBL 或 `ps7_init.tcl` 初始化 PS 和 DDR，再下载 `tof_demo.elf`。若使用 Debug 且停在 `main`，按 **F8 / Resume**。详见 [AMD 下载配置](https://docs.amd.com/r/2022.2-English/ug1400-vitis-embedded/Target-Setup-Page)。
3. **观察输出。** [main.c](software/apps/ranging/main.c) 在核对 IP 版本、型号和完成初始化后打印 `ready`。`recovered=1` 表示启动时曾成功清除总线。随后输出 CSV 表头和有效样本。以下是输出格式示例，距离随目标变化。

![串口预期输出示例。ready 表示初始化完成，数据字段依次为传感器序号、原始值和滤波值](docs/figures/serial.svg)

<details>
<summary>查看可复制的终端输出</summary>

```text
sensor=0 ready ID=0xEE recovered=0
sensor,raw_mm,filtered_mm
0,300,300
0,302,301
sensor=0 invalid RangeStatus=2
```

</details>

**验收方法**　用平整的漫反射目标正对窗口，例如先放在 200 mm，再移到 400 mm。每处记录多次有效读数，确认方向和量级正确，再移回原处看重复性。`invalid RangeStatus=…` 表示本次样本无效，滤波器不会吸收该样本。需要定量精度时按[校准指南](docs/calibration.md)记录误差和无效率。

**再次运行**　JTAG 下载掉电失效。仅修改 C 程序时重编译 ELF 即可，但每次重新运行前仍要给模块重新上电，或按模块规格拉低再释放 XSHUT。改动 BD、RTL、IP 参数、地址或 XDC 后，重新生成 bitstream 和 XSA，在 Vitis 平台执行 [Update Hardware Specification](https://docs.amd.com/r/2022.2-English/ug1400-vitis-embedded/Updating-the-Hardware-Specification)，清理并重建平台和应用，重新配置 FPGA。

### 实时曲线与导出

在仓库根目录运行以下命令，用支持 [Web Serial](https://developer.mozilla.org/en-US/docs/Web/API/Web_Serial_API) 的桌面 Chrome 或 Edge 打开 [本地监视器](http://127.0.0.1:8000)。页面文件都在 [tools/monitor](tools/monitor)，无需安装串口库。

```bash
python3 -m http.server 8000 --bind 127.0.0.1 --directory tools/monitor
```

- **没有开发板**　点击“演示数据”查看两路模拟曲线。下图来自该模式，不能用于评价实测精度。
- **连接开发板**　关闭占用同一端口的串口终端，结束演示，点击“连接串口”，选择板载 USB UART。选择通道可比较原始值与滤波值，旧版 `Distance: 300 mm` 输出也可读取。
- **单路故障**　新会话自动选择首条采样所在的通道，手动切换会解除暂停。图下显示所选通道的状态，[没有数据时提示等待](docs/figures/monitor-empty.png)。[某一路故障](docs/figures/monitor-fault.png)时只隐藏该路旧距离，另一路可继续采样。未选通道仍有故障时，计数栏上方会显示其编号和原因。
- **启动失败**　双路 AXI 基地址重复或滤波配置非法会让测距程序退出。即使日志折叠，页面也会[显示停止原因](docs/figures/monitor-startup.png)，并隐藏两路旧读数。[同一次启动有两处故障](docs/figures/monitor-mixed.png)时，顶部显示停机原因，选中 0 路仍能在图下看到该路读型号 ID 失败的错误码。
- **切换单双路**　保留串口连接时，让监视器收到新一轮初始化消息和采样表头。未参与本轮的通道会清除旧读数和告警，保留历史。每路收到新的有效样本后才显示距离。如果下载时丢失了启动消息，先导出记录，断开并重连串口后再启动程序。
- **切换到校准**　收到启动标记 `!WYF_CAL`、白靶或灰靶提示、有效参数时，监视器会[隐藏两路旧距离](docs/figures/monitor-calibration.png)，保留历史。即使错过首行，收到 `offset target` 或 `xtalk target` 失败消息也会结束两路旧采样。重新测距后曲线从新样本开始。
- **保存校准参数**　展开“连接说明与最近的设备消息”，复制[最近一次有效参数](docs/figures/monitor-profile.png)整行。它独立于最近 10 条日志，CSV 不包含该行。再次校准、清空或切换数据来源前请先另存。收到标靶提示后，白靶结果的串扰率须为 0，灰靶须为 8–524287（Q16.16 原始值）。[参数与标靶冲突](docs/figures/monitor-conflict.png)或[参数行无效](docs/figures/monitor-invalid.png)时会告警并保留上次有效值。没有提示时仍可接收独立参数行，请自行核对物理模块和校准来源。
- **记录结果**　曲线显示最近 120 次采样，在无效值和故障处断开。暂停时曲线、计数和读数冻结，采集、导出和状态提示继续更新。故障或重新就绪会立即隐藏旧距离，恢复显示时再刷新读数。[查看暂停期间的恢复提示](docs/figures/monitor-paused.png)。每路最多保留 5000 条采样，设备事件另计。开始新会话或清空前请先导出，清空会一并丢弃未收完的半行。清空或重连时，计数和距离栏会立即重置。串口仍连接时，清空记录会保留尚未解除的故障提示。
- **导出 CSV**　纯采样文件保留原来的五列。收到设备事件时，在末尾追加 `event,stage,rc,st,recovered`。即使初始化失败、尚无距离，也能导出故障原因。

| CSV 记录 | 如何读 |
| --- | --- |
| 采样 | `sequence` 按两路接收顺序递增。有效时 `range_status=0`，无效时距离留空，保留非零状态码。矛盾的 `invalid RangeStatus=0` 行不计入样本 |
| `failed` / `ready` | 按接收顺序插入，不占采样序号。故障行记录阶段和固件提供的错误码。重复基址或滤波配置非法时，`rc`、`st` 留空。就绪行的 `recovered=1` 表示启动时清除过总线 |
| `resume` | 同一份记录中，故障或重启后的首个样本。画图时从这里另起一段，避免跨故障连线。程序因配置错误退出后，两路分别标记恢复点，原始故障只记录一次 |

![本地双路测距监视器，演示数据，蓝色是原始距离，青色是滤波距离](docs/figures/monitor.png)

### 上板排查

| 现象 | 优先检查 |
| --- | --- |
| 只看到 FPGA，找不到 Cortex-A9 | JP2 是否断开、JP4 是否在 JTAG 档，断电调整后再上电。确认 JTAG 驱动正常 |
| 构建时缺少 `i2c_wyf.h`、基地址宏或驱动符号 | 核对 BSP 是否识别自定义 IP。按上表补齐驱动，按 Address Editor 定义基地址。若见 `*.c` 报错，用最新 [Makefile](hardware/ip/i2c_wyf/drivers/i2c_wyf_v2_0/src/Makefile) 重新生成 BSP |
| 串口空白或乱码 | 先看是否停在 `main`，再检查数据线、COM 占用、115200 8N1、UART0 引脚和 BSP 的 `stdout` |
| 测距程序已停止 | 若提示基地址重复，核对两套 IP 和 `WYF_SECOND_BASEADDR`。若提示滤波配置无效，先确认中位数窗口为 1–15 之间的奇数。修正后重编并下载 |
| `rc=-5` | 检查是否下载了对应比特流，核对 AXI 基地址、100 MHz 时钟、复位释放和轮询上限 |
| `rc=-3` 或 `STATUS=0x06` | 从机未应答。先核对 D8 和 D9、共地、上拉、XSHUT、7 位地址 `0x29` |
| `rc=-4` 或 `STATUS` 的 bit 3 置位 | 检查哪根线持续为低，确认两根线都是 `inout`，排除短路和电平问题 |
| `rc=-6` 或 `STATUS` 的 bit 4 置位 | 检查发送高电平时 SDA 是否被外部持续拉低，以及总线清除后 SDA 是否释放 |
| `rc=-8` | IP 版本不匹配。使用本次生成的 XSA 和 v2.0 驱动，检查 `VERSION` |
| `rc=-10` | 型号 ID 错误。对照[读时序](docs/timing/read.svg)，确认 `0xC0` 读回 `0xEE` |
| `StaticInit` 或其他初始化阶段出现 `rc=-16, ST=-50` 或 `rc=-17, ST=-4` | 检查参考 SPAD 数和时序寄存器读回值，排查硬复位、供电和总线完整性。详见[故障表](docs/calibration.md#6-排查失败阶段) |
| `rc=-11`、`rc=-13` 或 `invalid RangeStatus` | 记录失败阶段、`ST` 或 `RangeStatus`，按[故障表](docs/calibration.md)排查复位、中断清除和光学条件 |

<details>
<summary><strong>用 ILA 对照读 ID 的最后几个状态</strong></summary>

ILA 采样时钟选 `s00_axi_aclk`，探测 `state[7:0]` 与 `data_rd[7:0]`。可用 `state == 8'h06`（RX）触发，100 MHz 下建议至少 16 384 个采样点并预留足够触发后空间。若还要看 `status`，需在层级内额外标记该网络。要看完整读事务，建议用 65 536 个采样点并在 `BUS_FREE` 附近触发。

![默认 125 MHz RTL 仿真中，读 ID 事务的末段，FINISH 返回 IDLE 时状态变为 DONE，data_rd 更新为 EE](docs/figures/capture.svg)

上图取自 `python3 tests/run.py --vcd` 在默认 125 MHz 下的**仿真**，时间是本次 testbench 内的绝对时间。对照板上波形时重点看状态顺序和 RX 提交时刻。

</details>

## 寄存器表

偏移为字节数。AXI4-Lite 数据宽度 32 位，寄存器按 4 字节对齐，支持 `WSTRB`。

| 偏移 | 名称 | 权限 | 用途 |
| --- | --- | --- | --- |
| `0x00` | ENABLE | R/W | bit 0 从 0 变 1 启动一次，保持高不会重发 |
| `0x04` | RW | R/W | bit 0 为 0 写、1 读 |
| `0x08` | ADDR | R/W | bits 6:0，填 7 位地址 `0x29` |
| `0x0C` | REG | R/W | bits 7:0，器件寄存器索引 |
| `0x10` | TX | R/W | TX 窗口第一个 32 位字的别名，低 8 位为首字节 |
| `0x14` | STATUS | R | bit 0 BUSY · bit 1 DONE · bit 2 NACK · bit 3 BUS_TIMEOUT · bit 4 LINE_ERROR |
| `0x18` | LENGTH | R/W | 实际字节数 1–16，复位为 1 |
| `0x1C` | IRQ_ENABLE | R/W | bit 0 允许高电平完成中断，复位时关闭 |
| `0x20` | IRQ_PENDING | R/W1C | bit 0 表示有完成事件，写 1 确认。屏蔽时也保留事件 |
| `0x24` | RECOVER | W | 空闲时写 1 发起总线清除，读回 0 |
| `0x28` | RX | R | bits 7:0，最近一次成功读取的首字节 |
| `0x2C` | VERSION | R | IP 2.0 返回 `0x00020000`，无法区分工程补丁版本 |
| `0x40–0x4C` | TX_BUFFER | R/W | 4 个 32 位字，第一个传输字节放在 `0x40[7:0]` |
| `0x50–0x5C` | RX_BUFFER | R | 同一打包顺序，STOP 成功后一次提交整块数据 |

先确认空闲，再写 `ENABLE=0`、配置参数并写 `ENABLE=1`。新命令清除上一次的完成和错误位。忙时的启动沿会被忽略，没有命令队列。多任务访问同一实例时需串行化。

**DONE 也可能表示失败。** 等待 BUSY 清零且 DONE 置位后，先检查错误，再读 RX。失败时 RX 保留旧值。总线任一半周期耗时达到约 10 ms 时，硬件释放两根线并置 BUS_TIMEOUT。软件的 `polls` 是读状态寄存器的次数上限，软件超时不会取消硬件事务。

**边界与中断**　4 KiB 窗口内未映射或未对齐的访问、非法长度、跨过寄存器 `0xFF` 的启动、忙时请求恢复都会返回 `SLVERR`。写只读寄存器会被忽略。已启动的总线事务无论成功或失败均会产生完成事件，新命令会清除上次事件。确认中断不清除结果。

- [C 驱动](hardware/ip/i2c_wyf/drivers/i2c_wyf_v2_0/src/i2c_wyf.h) 提供 `Read8`、`Write8` 及连续收发函数。例如 `I2C_WYF_Read(base, 0x29, 0x14, buf, 12, polls)` 在返回 0 后才可消费 `buf`。常规测距请走 ST API，避免干扰测量流程。
- **寄存器自检**　仅在控制器空闲且可独占时运行。[BSP 自检](hardware/ip/i2c_wyf/drivers/i2c_wyf_v2_0/src/i2c_wyf_selftest.c)检查 4 个 TX 字，[JTAG 自检](docs/migration.md#使用-ip-自带示例时)只检查 TX0。两者先连续读取两次原值，结果不一致就停止。JTAG 自检使用一对互补图案、5 组位号掩码和一组全零或全一图案，检查单个位固定读 0、固定读 1、跟随另一位或其反码的情况。读通路持续异常时原始快照也可能有误，失败后请在发送前重新装载可信数据。
- [Zynq 中断示例](software/apps/irq/README.md) 单独演示 `StartRead`、`Finish`、`IrqAck` 与 GIC。中断来自 IP 的 `irq`，与传感器的 `GPIO1` 分开。调用 `Finish` 接收时使用原请求长度，写和恢复操作传 `NULL, 0`。示例等待超时时打印 `STATUS` 和 `IRQ_PENDING`，便于区分控制器仍忙和完成中断尚未处理。
- **从 v1.x 升级**　使用新版封装、约束和驱动重新生成比特流、XSA 和 BSP。原单字节调用方式仍可使用。`I2C_WYF_CheckVersion` 只能区分接口版本。核对封装修订号请查看 [component.xml](hardware/ip/i2c_wyf/component.xml) 和[迁移说明](docs/migration.md)。

## 初始化与校准

**首次上板保持默认 `WYF_RANGE` 即可。** 让 XSHUT 保持高电平，先给模块上电或硬复位，再启动程序。串口显示 `sensor=0 ready` 后，程序会循环执行单次测距，只在 ST 返回有效样本时打印毫米数。

![初始化时检查 NVM 和时序参数，通过后管理或恢复 SPAD，执行 VHV 与相位校准](docs/figures/boot.svg)

[初始化代码](software/lib/vl53l0x/vl53l0x.c) 从器件 NVM 读取参考信息，加载 ST 调优表，配置数据就绪中断和测量质量检查。没有用户参数时保留出厂偏移、关闭串扰补偿。即使恢复了参数，每次冷启动也会重做温度相关的 VHV 和相位校准。

**什么时候会用到软件串扰补偿？** 示例保持默认线性增益 1000，启用补偿时由传感器处理。直接调用 ST API 修改增益并启用补偿时，软件先检查剩余信号和输出范围。以下是[寄存器模型中的两种情况](docs/calibration.md#非默认线性增益下的串扰补偿)，数值用于复核算法。

![增益 999 的软件串扰补偿示例，剩余信号充足时从 100 mm 校正到 160 mm，信号不足时拒绝样本](docs/figures/compensation.svg)

**为什么读回的串扰率和保存的参数不同？** 在默认增益下，单项查询返回芯片实际使用的值，Sigma 也按这个值计算。批量获取参数时，只要寄存器与配置匹配，就保留软件设置的低 3 位。下图中的 1088 和 1093 是同一个配置在不同环节使用的定点数。

![配置值为 1093 时，硬件写入 136，读回等效值 1088。参数快照和软件补偿保留 1093](docs/figures/xtalk-rate.svg)

**为什么 33 ms 的预算会读回 32.908 ms？** 芯片把超时编码为整数时钟数。驱动用解码后的时长判断样本质量，快照则尽量保留可恢复的原始请求。下图中，两种请求得到相同编码，因此这个临界样本都会被滤除。图中数值来自[寄存器模型](tests/firmware/test_sensor.c)。

![33000 和 32908 微秒请求都编码成 0x028A，最终测距 15329 微秒，样本均超过 Sigma 阈值](docs/figures/timing-budget.svg)

**恢复最终测距**　使用 ST 接口时，若关闭最终步后又关闭预测距，原有的超时编码可能不再适用。建议显式启用最终步，让驱动按保留的预算重新计算。下图来自[时序回归](tests/firmware/test_parameters.c)，包含 151 组预算。处理错误码与恢复方式见[校准与故障恢复](docs/calibration.md#校准异常与测距恢复)。

![外部恢复最终步时，读取开关后有 29 组预算被拦截，显式启用后 151 组均可采样和恢复参数](docs/figures/final-restore.svg)

**自定义激光脉冲周期**　下图比较两个独立的 33 ms 配置。左侧可以切换周期并重新进行相位校准，右侧无法给最终测距留下有效时钟，保留原配置。若写入中途发生通信故障，请复位并重新初始化传感器。详见[时序与限值设置](docs/calibration.md#自定义测距时序与信号限值)。

![两种 VCSEL 周期切换结果，可用配置校准一次，不可用配置不写寄存器](docs/figures/vcsel.svg)

**校准报错后怎么办？**　上板时先停止采样，检查总线，复位并重新初始化传感器。只清中断不足以确认配置有效。参考 SPAD 管理失败后，即使序列已恢复，也不能只重做相位校准。下图专门展示相位校准返回 `ST=-6` 后的模型重试。默认示例保留调优表中的周期。

![错误中断后，重新校准成功才允许采样。下一次采样启动普通测距一次，读回预算 32953 微秒](docs/figures/phase-recovery.svg)

**使用 ST 的非阻塞单次测量时**，请在启动后等待就绪、读回结果并清中断，再修改配置。若决定丢弃未读结果，先显式停止。详见[测量状态与故障恢复](docs/calibration.md#校准异常与测距恢复)。

![串扰补偿模型对照，1079 mm 时旧版误接受，新版保持拒绝](docs/figures/sigma-xtalk.svg)

图中把信号阈值调低至 12/128 MCPS 来复现边界。默认阈值仍为 0.25 MCPS。图示数据来自寄存器模型，[测量条件与断言](docs/verification.md#阶段一--错误回归)可在本地复跑。

| [board_config.h](software/apps/ranging/board_config.h) 的 `WYF_MODE` | 适用场景 | 程序行为 |
| --- | --- | --- |
| `WYF_RANGE` | 首次上板或正常使用 | 自动初始化，循环测距，可加载本机 `WYF_PROFILE` |
| `WYF_OFFSET` | 已摆好白色参考靶 | 默认 100 mm，采集 50 次，输出带偏移的参数 |
| `WYF_XTALK` | 已装最终盖板，完成偏移校准 | 按实测灰靶距离采集 50 次，保留有效 SPAD 数的 Q8.8 小数位，求均值后舍入。补偿率通过[范围检查](docs/calibration.md#4-参数保存和温度变化)才写入 |

模式名拼写错误会在编译时被拦截。校准程序只访问主基地址，双路请[逐颗标定](docs/calibration.md#5-两颗传感器分别校准)。

**[按步骤完成白靶、灰靶校准并保存参数 →](docs/calibration.md)**　两项校准都要先摆好标靶再启动。项目默认从 50 次原始测量中筛选有效样本，要求至少 40 个读数落在有效距离中位数 ±20 mm 内。这是可调的项目策略，不能替代靶距核对。把串口输出的一行 `#define WYF_PROFILE ...` 保存进配置头文件，切回 `WYF_RANGE` 后重新编译。示例不写传感器 NVM，也不会自动写开发板 Flash。

<details>
<summary><strong>测距原理和 ST 四种参考配置</strong></summary>

![VL53L0X 用 940 nm VCSEL 发射红外光，经目标反射后由 SPAD 阵列接收](docs/figures/sensor.svg)

测距核心根据光的往返时间估算距离，主机通过寄存器读取结果。参见 [ST DS11555 图 1](https://www.st.com/resource/en/datasheet/vl53l0x.pdf#page=3)。

![ST 示例配置的时间预算和白靶典型最大距离。本工程的 33 ms 预算未开启长距配置](docs/figures/profiles.svg)

图中四组数据来自 [ST UM2039 表 6](https://www.st.com/resource/en/user_manual/um2039-world-smallest-timeofflight-ranging-and-gesture-detection-sensor-application-programming-interface-stmicroelectronics.pdf#page=22)。其中 2 m 对应特定暗环境、白靶与长距配置，详见 [DS11555 表 12](https://www.st.com/resource/en/datasheet/vl53l0x.pdf#page=23)。本程序使用 33 ms 预算、0.25 MCPS 信号阈值与 18 mm Sigma 阈值，未启用长距配置。

</details>

### 在自己的应用中读取距离

保留原来的 [VL53L0X_Init 和 VL53L0X_ReadSingle](software/lib/vl53l0x/vl53l0x.h) 接口。每次传感器硬复位后只初始化一次。使用已保存参数时，将初始化调用换成 `VL53L0X_InitWithProfile(base, &saved)`。

```c
#include "vl53l0x.h"
#include "xil_printf.h"

int run_sensor(UINTPTR base)
{
    int rc = VL53L0X_Init(base);
    while (rc == I2C_WYF_OK || rc == VL53L0X_INVALID_RANGE) {
        u16 mm;
        rc = VL53L0X_ReadSingle(base, &mm);
        if (rc == I2C_WYF_OK)
            xil_printf("Distance: %d mm\r\n", (int)mm);
    }
    return rc;
}
```

[平台层](software/lib/vl53l0x/vl53l0x_platform.c) 将 1–16 字节的连续访问保留在同一笔事务中。单次测量完成后读取稳定的结果块，再清中断。距离仍按大端组合，`0x01 0x2C` 表示 **300 mm**。应用只接收 ST API 的 `RangeStatus == 0`，异常时不覆盖上一次读数。上述兼容接口面向单路。双路示例为每颗传感器分配独立的 `VL53L0X_Context`，使用 `VL53L0X_Open` 和 `VL53L0X_Sample`，调用需串行化。

> **验证范围**　测试链接了实际 ST 核心和本项目平台层，模拟器提供寄存器与中断响应。它能检查校准顺序、参数换算及错误路径。板级电气时序、真实光学误差和最终盖板的补偿效果仍需实测。

集成依据包括 [ST UM2039 第 2–4 章](https://www.st.com/resource/en/user_manual/um2039-world-smallest-timeofflight-ranging-and-gesture-detection-sensor-application-programming-interface-stmicroelectronics.pdf)、[STSW-IMG005](https://www.st.com/en/embedded-software/stsw-img005.html)（[ST 官方简介 PDF](https://www.st.com/resource/en/data_brief/stsw-img005.pdf)） 和[第三方源码及许可说明](third_party/vl53l0x/README.md)。

---

[工程图集与早期实验数据](docs/gallery.md) · [上板排查](#上板排查) · [返回上板指南](#接入开发板)
