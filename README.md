# FPGA I²C Master · VL53L0X 激光测距

[![RTL and driver tests](https://github.com/YufeiWang-cn/I2C-Simplified-Version/actions/workflows/test.yml/badge.svg?branch=main)](https://github.com/YufeiWang-cn/I2C-Simplified-Version/actions/workflows/test.yml)
**Verilog** · **AXI4-Lite** · **PYNQ-Z1** · **C99** · **STSW-IMG005**

[上板指南](#接入开发板)　[四线接线图](#模块接线)　[下载与串口](#下载和串口验收)　[工程图集](图片/README.md)　[标靶校准](docs/calibration.md)

用一笔寄存器读取看懂 FPGA 上的 I²C。处理器只需给出器件地址 `0x29` 和寄存器 `0xC0`，主机就会依次发出写地址、寄存器索引、重复起始和读地址。VL53L0X 复位后的型号 ID 应为 **`0xEE`**。

![读取型号 ID，在线上依次传输 0x52、0xC0、重复起始、0x53 和 0xEE，主机发出 NACK 后停止](docs/timing/read.svg)

**读图提示**　蓝线是 SCL，绿线是 SDA，紫色列是每个字节后的第 9 个时钟。图中的 `Sr` 让主机在同一笔事务内从写切换到读。最后的 `N` 由主机发出，表示只读一个字节，属于正常结束。

[运行仿真](#运行仿真) · [总线时序](#总线时序) · [硬件结构](#硬件结构) · [寄存器表](#寄存器表) · [初始化与校准](#初始化与校准) · [旧版迁移](代码备份/README.md)

## 运行仿真

在仓库根目录执行以下命令。需要 Python 3.8+、GCC、Icarus Verilog 和 vvp，无需安装 Vivado 或接开发板。

```bash
# Ubuntu / Debian
sudo apt install python3 gcc iverilog
python3 tests/run.py
```

Windows 安装相同工具并加入 PATH 后，可运行 `py -3 tests/run.py`。

| 测试 | 检查内容 |
| --- | --- |
| [总线仿真](tests/i2c_tb.sv) | 模拟从机逐位检查地址和数据，在 125 MHz、100 MHz 和 10 MHz 下覆盖 ACK、各阶段拒答、重复起始、时钟拉伸、总线卡低、复位与恢复 |
| [AXI 仿真](tests/axi_tb.sv) | 写地址与数据先后到达、字节使能、响应反压，先模拟无设备应答，再通过 AXI 读回型号 ID |
| [AXI 驱动](tests/c/test_driver.c) 与 [ST 平台层](tests/c/test_platform.c) | 检查寄存器访问、大端字节序、边界及首个总线错误 |
| [VL53L0X 集成测试](tests/c/test_sensor.c) | 实际运行 ST 核心，用[寄存器模型](tests/c/sensor_model.c)验证初始化、50 次采样校准、参数恢复、无效样本和超时 |
| [时序图校验](tests/timing.py) | 解码仿真引脚记录，逐一核对字节、应答和两张 SVG |

```bash
python3 tests/run.py --vcd             # 用 GTKWave 打开 build/i2c.vcd
python3 tests/run.py --update-figures  # 根据默认配置的最新波形重绘两张图
yosys -s tests/synth.ys                # 可选，检查 7 系列综合结果和两个 IOBUF
```

## 总线时序

![单主机、两路上拉和多个不同地址的设备共享一条总线](docs/figures/bus.svg)

本 IP 支持单主机、7 位寻址、8 位寄存器索引和单字节读写。多个从机可使用不同地址共享总线。当前测距程序只管理一颗 VL53L0X，硬件未实现多主仲裁或突发传输。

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
- **P**　SCL 为高时，SDA 从低变高。普通数据位只在 SCL 低时切换，高电平期间保持稳定。详见 [NXP UM10204 §3.1 与表 11](https://www.nxp.com/docs/en/user-guide/UM10204.pdf)。

读、写两张完整波形均由**当前 RTL 数字仿真**生成，时间轴取自 `scl`、`sda` 的边沿。默认 `CLK_HZ = 125000000`、`I2C_HZ = 100000`，半周期向上取整为 625 个输入周期。理想上拉下还需两拍同步 SCL，实得约 **99.84 kHz**。实际硬件的上升沿、布线和时钟拉伸会影响速率。

## 硬件结构

![AXI4-Lite 寄存器连接单字节状态机和开漏端口，内部 divider 输出时钟使能](docs/figures/core.svg)

[AXI 包装层](hdl) 把软件命令交给 [i2c_master](src/i2c_master.v)。[divider](src/divider.v) 产生使能脉冲，所有寄存器使用同一时钟。[top](src/top.v) 只拉低或释放总线，并对两个输入各做两级同步，因此主机能等待从机释放 SCL。

**只用 Verilog 时**，加入 [src](src) 里的三个 `.v` 文件，以 `top` 为入口。所有命令输入与 `clk` 同步，`en` 上升沿锁存参数，`status[3:0]` 与[寄存器表](#寄存器表)一致。其他板卡可从 [XDC 模板](src/i2c_wyf_v1_0.xdc) 开始填写。

<details>
<summary><strong>展开对照写入与读取的状态机</strong></summary>

![左右对照单字节写和读。读操作多出重复起始、读地址和主机 NACK](docs/figures/transactions.svg)

`ACK` 状态检查从机应答，`NACK` 状态由主机主动结束单字节读取。判断故障应看 `STATUS` 的错误位。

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
- **准备下载。** 断电时将 `JP4` 设为 JTAG，`JP2` 保持断开以使用级联 JTAG，`JP5` 按实际供电来源选择。用数据线连接电脑与 `J14`（USB-JTAG/UART）。详见 [Digilent 板卡手册 §3、§6](https://digilent.com/reference/_media/reference/programmable-logic/pynq-z1/pynq-rm.pdf#page=7)。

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

1. 在 **Settings → IP → Repository** 添加包含 [component.xml](component.xml) 的**仓库根目录**，刷新 IP Catalog。回到 BD，添加 `xilinx.com:user:i2c_wyf:1.0`（revision 4）。旧工程先在 **Report IP Status** 中升级 IP 并重新生成输出产品。
2. 双击 `i2c_wyf_0`，在 **I2C controller** 页将 `CLK_HZ` 从默认的 `125000000` 改为 **`100000000`**，`I2C_HZ` 设 **`100000`**。前者应等于 `s00_axi_aclk` 的实际频率，支持 10–250 MHz，后者支持 1–100 kHz。AXI 数据宽度 32 位、本地地址宽度 6 位，保持默认。
3. 运行 **Run Connection Automation**，选择 `i2c_wyf_0/S00_AXI`，主端选择 `processing_system7_0/M_AXI_GP0`，时钟选 `FCLK_CLK0`。允许工具插入 AXI Interconnect 或 SmartConnect，以及 Processor System Reset。

![PS 的 GP0 经过 AXI 互连访问 i2c_wyf。100 MHz 时钟同时驱动 AXI 与复位模块](docs/figures/vivado.svg)

| 端口 | 应接到 |
| --- | --- |
| `M_AXI_GP0_ACLK`、互连各 ACLK、`s00_axi_aclk`、`slowest_sync_clk` | 同一根 `FCLK_CLK0` |
| 复位模块 `ext_reset_in` | `FCLK_RESET0_N`，检查外部复位极性为低有效 |
| IP 的 `s00_axi_aresetn` | 复位模块 `peripheral_aresetn`，互连复位保留自动生成的连接 |
| `scl`、`sda` | 分别右键 **Make External**，选中外部端口按 F2 改名为 `scl`、`sda`，方向均为 `inout` |
| `state[7:0]`、`data_rd[7:0]` | 可留空或在 PL 内接 ILA。无需引到板外 |

打开 **Address Editor → Assign All**，记录分配给 `i2c_wyf_0/S00_AXI` 的起始地址。旧工程是 `0x43C00000`，新工程以本次分配结果为准。它与传感器的 I²C 地址 `0x29` 分属两个地址空间。

### 生成比特流与导出硬件

1. **Validate Design**（F6），检查时钟、复位和地址映射。保存 BD，在 Sources 中右键 `design_1.bd`，执行 **Create HDL Wrapper → Let Vivado manage wrapper and auto-update**，确认 `design_1_wrapper` 为顶层。
2. **Add Sources → Add or create constraints**，加入 [PYNQ-Z1 专用约束](examples/pynq-z1/i2c.xdc)。文件的有效内容如下，已加入文件就无需再粘贴一次。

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
| [测距程序](examples/vl53l0x) | `main.c`、`vl53l0x.c`、`vl53l0x_platform.c` | `examples/vl53l0x` |
| [ST API 1.0.2](third_party/vl53l0x) | `third_party/vl53l0x/core/src` 下全部 5 个 `.c` | `third_party/vl53l0x/core/inc` |
| [AXI 驱动](drivers/i2c_wyf_v1_0/src) | BSP 已包含驱动时跳过。否则加入 `i2c_wyf.c` | 同目录的 `i2c_wyf.h` |

在 **Properties → C/C++ Build → Settings → ARM v7 gcc compiler** 中配置以下选项，然后 **Build Project**，确认生成 `Debug/tof_demo.elf` 或 `Release/tof_demo.elf`。

- **Directories**　把头文件实际所在的目录加入 `-I`。可直接指向上表的目录，或指向已复制到应用的目录。不要导入 `tests/c` 的模拟 BSP。
- **Miscellaneous**　使用 `-std=gnu99`，ST 源码用到了 GNU 宏扩展。
- **Symbols**　ST 默认按 1.8 V I/O 配置。只有确认**传感器侧**使用 2.8 V I/O 时，才对整个应用定义 `USE_I2C_2V8`，确保 `vl53l0x_api.c` 也能看到。不能只根据 VIN 选择此宏。
- **首次运行**　保留 [board_config.h](examples/vl53l0x/board_config.h) 的 `WYF_RANGE`，不定义 `WYF_PROFILE`。首次参考校准自动执行，暂时无需白靶或灰靶。

### 下载和串口验收

1. **上电检查。** 确认模块已冷启动，XSHUT 为高。接好 `J14` 并上电，在设备管理器的“端口”里找出 USB Serial Port 对应的 COM 号。在串口工具或 Vitis Serial Terminal 里选此端口，设为 **115200、8 数据位、无校验、1 停止位、无流控**，先打开串口。
2. **下载运行。** 在应用上右键 **Run As → Launch on Hardware**（单应用）。选择板载 JTAG 和 Cortex-A9 #0。第一次在 **Run Configurations → Target Setup** 中核对使用当前 XSA 的比特流并启用 **Program FPGA**，由同平台 FSBL 或 `ps7_init.tcl` 初始化 PS 和 DDR，再下载 `tof_demo.elf`。若使用 Debug 且停在 `main`，按 **F8 / Resume**。详见 [AMD 下载配置](https://docs.amd.com/r/2022.2-English/ug1400-vitis-embedded/Target-Setup-Page)。
3. **观察输出。** [main.c](examples/vl53l0x/main.c) 先打印启动模式，读到正确 ID 且初始化成功后才打印 `ready`。每次单次测量结束后延时约 1 秒。以下是输出格式示例，距离随目标变化。

![串口预期输出示例。boot 表示开始运行，ready 表示初始化完成，Distance 表示有效的毫米读数](docs/figures/serial.svg)

<details>
<summary>查看可复制的终端输出</summary>

```text
VL53L0X boot, mode=0
VL53L0X ready, ID=0xEE, SPAD + VHV + phase OK
Distance: 300 mm
```

</details>

**验收方法**　用平整的漫反射目标正对窗口，例如先放在 200 mm，再移到 400 mm。每处记录多次有效读数，确认方向和量级正确，再移回原处看重复性。`Invalid range` 表示本次样本无效。需要定量精度时按[校准指南](docs/calibration.md)记录误差和无效率。

**再次运行**　JTAG 下载掉电失效。仅修改 C 程序时重编译 ELF 即可，但每次重新运行前仍要给模块重新上电，或按模块规格拉低再释放 XSHUT。改动 BD、RTL、IP 参数、地址或 XDC 后，重新生成 bitstream 和 XSA，在 Vitis 平台执行 [Update Hardware Specification](https://docs.amd.com/r/2022.2-English/ug1400-vitis-embedded/Updating-the-Hardware-Specification)，清理并重建平台和应用，重新配置 FPGA。

### 上板排查

| 现象 | 优先检查 |
| --- | --- |
| 只看到 FPGA，找不到 Cortex-A9 | JP2 是否断开、JP4 是否在 JTAG 档，断电调整后再上电。确认 JTAG 驱动正常 |
| 构建时缺少 `i2c_wyf.h`、基地址宏或驱动符号 | 核对 BSP 是否识别自定义 IP。按上表补齐驱动，按 Address Editor 定义基地址。若见 `*.c` 报错，用最新 [Makefile](drivers/i2c_wyf_v1_0/src/Makefile) 重新生成 BSP |
| 串口空白或乱码 | 先看是否停在 `main`，再检查数据线、COM 占用、115200 8N1、UART0 引脚和 BSP 的 `stdout` |
| 只有 `boot` 或 `rc=-5` | 检查是否下载了对应比特流，核对 AXI 基地址、100 MHz 时钟、复位释放和轮询上限 |
| `rc=-3` 或 `STATUS=0x06` | 从机未应答。先核对 D8 和 D9、共地、上拉、XSHUT、7 位地址 `0x29` |
| `rc=-4` 或 `STATUS` 的 bit 3 置位 | 检查哪根线持续为低，确认两根线都是 `inout`，排除短路和电平问题 |
| `rc=-10` | 型号 ID 错误。对照[读时序](docs/timing/read.svg)，确认 `0xC0` 读回 `0xEE` |
| `rc=-11`、`rc=-13` 或 `Invalid range` | 记录失败阶段、`ST` 或 `RangeStatus`，按[故障表](docs/calibration.md)排查复位、中断清除和光学条件 |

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
| `0x10` | TX | R/W | bits 7:0，待写字节 |
| `0x14` | STATUS | R | bit 0 BUSY · bit 1 DONE · bit 2 NACK · bit 3 BUS_TIMEOUT |
| `0x28` | RX | R | bits 7:0，最近一次成功读取的完整字节 |

先确认空闲，再写 `ENABLE=0`、配置参数并写 `ENABLE=1`。新命令清除上一次的完成和错误位。忙时的启动沿会被忽略，没有命令队列。多任务访问同一实例时需串行化。

**DONE 也可能表示失败。** 等待 BUSY 清零且 DONE 置位后，先检查错误，再读 RX。失败时 RX 保留旧值。总线任一半周期耗时达到约 10 ms 时，硬件释放两根线并置 BUS_TIMEOUT。软件的 `polls` 是读状态寄存器的次数上限，软件超时不会取消硬件事务。

## 初始化与校准

**首次上板保持默认 `WYF_RANGE` 即可。** 让 XSHUT 保持高电平，先给模块上电或硬复位，再启动程序。串口显示 `VL53L0X ready` 后，程序会循环执行单次测距，只在 ST 返回有效样本时打印毫米数。

![冷启动后先 DataInit、StaticInit，再管理或恢复 SPAD，执行 VHV 与相位校准](docs/figures/boot.svg)

[初始化代码](examples/vl53l0x/vl53l0x.c) 从器件 NVM 读取参考信息，加载 ST 调优表，配置数据就绪中断和测量质量检查。没有用户参数时保留出厂偏移、关闭串扰补偿。即使恢复了参数，每次冷启动也会重做温度相关的 VHV 和相位校准。

| [board_config.h](examples/vl53l0x/board_config.h) 的 `WYF_MODE` | 适用场景 | 程序行为 |
| --- | --- | --- |
| `WYF_RANGE` | 首次上板或正常使用 | 自动初始化，循环测距，可加载本机 `WYF_PROFILE` |
| `WYF_OFFSET` | 已摆好白色参考靶 | 默认 100 mm，采集 50 次，输出带偏移的参数 |
| `WYF_XTALK` | 已装最终盖板，完成偏移校准 | 按实测灰靶距离采集 50 次，输出包含串扰的参数 |

**[按步骤完成白靶、灰靶校准并保存参数 →](docs/calibration.md)**　两项校准都要先摆好标靶再启动。把串口输出的一行 `#define WYF_PROFILE ...` 保存进配置头文件，切回 `WYF_RANGE` 后重新编译。示例不写传感器 NVM，也不会自动写开发板 Flash。

<details>
<summary><strong>测距原理和 ST 四种参考配置</strong></summary>

![VL53L0X 用 940 nm VCSEL 发射红外光，经目标反射后由 SPAD 阵列接收](docs/figures/sensor.svg)

测距核心根据光的往返时间估算距离，主机通过寄存器读取结果。参见 [ST DS11555 图 1](https://www.st.com/resource/en/datasheet/vl53l0x.pdf#page=3)。

![ST 示例配置的时间预算和白靶典型最大距离。本工程的 33 ms 预算未开启长距配置](docs/figures/profiles.svg)

图中四组数据来自 [ST UM2039 表 6](https://www.st.com/resource/en/user_manual/um2039-world-smallest-timeofflight-ranging-and-gesture-detection-sensor-application-programming-interface-stmicroelectronics.pdf#page=22)。其中 2 m 对应特定暗环境、白靶与长距配置，详见 [DS11555 表 12](https://www.st.com/resource/en/datasheet/vl53l0x.pdf#page=23)。本程序使用 33 ms 预算、0.25 MCPS 信号阈值与 18 mm Sigma 阈值，未启用长距配置。

</details>

### 在自己的应用中读取距离

保留原来的 [VL53L0X_Init 和 VL53L0X_ReadSingle](examples/vl53l0x/vl53l0x.h) 接口。每次传感器硬复位后只初始化一次。使用已保存参数时，将初始化调用换成 `VL53L0X_InitWithProfile(base, &saved)`。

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

[平台层](examples/vl53l0x/vl53l0x_platform.c) 将多字节访问拆成连续地址的单字节事务。单次测量完成后读取稳定的结果块，再清中断。距离仍按大端组合，`0x01 0x2C` 表示 **300 mm**。应用只接收 ST API 的 `RangeStatus == 0`，异常时不覆盖上一次读数。当前封装支持一个传感器，调用需串行化。

> **验证范围**　测试链接了实际 ST 核心和本项目平台层，模拟器提供寄存器与中断响应。它能检查校准顺序、参数换算及错误路径。板级电气时序、真实光学误差和最终盖板的补偿效果仍需实测。

集成依据包括 [ST UM2039 第 2–4 章](https://www.st.com/resource/en/user_manual/um2039-world-smallest-timeofflight-ranging-and-gesture-detection-sensor-application-programming-interface-stmicroelectronics.pdf)、[STSW-IMG005](https://www.st.com/en/embedded-software/stsw-img005.html) 和[第三方源码及许可说明](third_party/vl53l0x/README.md)。

---

[工程图集与早期实验数据](图片/README.md) · [上板排查](#上板排查) · [返回上板指南](#接入开发板)
