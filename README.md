# FPGA I²C Master · VL53L0X 激光测距

[![RTL and driver tests](https://github.com/YufeiWang-cn/I2C-Simplified-Version/actions/workflows/test.yml/badge.svg?branch=main)](https://github.com/YufeiWang-cn/I2C-Simplified-Version/actions/workflows/test.yml)
**Verilog** · **AXI4-Lite** · **Zynq-7000** · **C99**

用一笔寄存器读取看懂 FPGA 上的 I²C。处理器只需给出器件地址 `0x29` 和寄存器 `0xC0`，主机就会依次发出写地址、寄存器索引、重复起始和读地址。VL53L0X 复位后的型号 ID 应为 **`0xEE`**。

![读取型号 ID，在线上依次传输 0x52、0xC0、重复起始、0x53 和 0xEE，主机发出 NACK 后停止](docs/timing/read.svg)

**读图提示**　蓝线是 SCL，绿线是 SDA，紫色列是每个字节后的第 9 个时钟。图中的 `Sr` 让主机在同一笔事务内从写切换到读。最后的 `N` 由主机发出，表示只读一个字节，属于正常结束。

[运行仿真](#运行仿真) · [总线时序](#总线时序) · [接入开发板](#接入开发板) · [寄存器表](#寄存器表) · [单次测距](#单次测距) · [旧版迁移](代码备份/README.md)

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
| [总线仿真](tests/i2c_tb.sv) | 模拟从机逐位检查地址和数据，覆盖 ACK、各阶段拒答、重复起始、时钟拉伸、总线卡低、复位与恢复 |
| [AXI 仿真](tests/axi_tb.sv) | 写地址与数据先后到达、字节使能、响应反压，先模拟无设备应答，再通过 AXI 读回型号 ID |
| [C 驱动测试](tests/c/test_driver.c) | 用模拟 BSP 检查访问顺序、错误返回、超时、无效样本及 `0x012C → 300 mm` |
| [时序图校验](tests/timing.py) | 解码仿真引脚记录，逐一核对字节、应答和两张 SVG |

```bash
python3 tests/run.py --vcd             # 用 GTKWave 打开 build/i2c.vcd
python3 tests/run.py --update-figures  # 根据默认配置的最新波形重绘两张图
yosys -s tests/synth.ys                # 可选，检查 7 系列综合结果和两个 IOBUF
```

## 总线时序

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

两图均由**当前 RTL 数字仿真**生成，时间轴取自 `scl`、`sda` 的边沿。默认 `CLK_HZ = 125000000`、`I2C_HZ = 100000`，半周期向上取整为 625 个输入周期。理想上拉下还需两拍同步 SCL，实得约 **99.84 kHz**。实际硬件的上升沿、布线和时钟拉伸会影响速率。

## 接入开发板

```text
ARM / 裸机 C  ◄── AXI4-Lite ──►  i2c_wyf  ◄── SCL / SDA ──►  VL53L0X
                               │
                               └── state[7:0] · data_rd[7:0]  →  ILA
```

1. **导入 IP**　在 Vivado 的 IP Repository 中添加包含 [component.xml](component.xml) 的目录，刷新 IP Catalog，添加 `xilinx.com:user:i2c_wyf:1.0`。原工程升级到 revision 4 后重新生成输出产品和 BSP。
2. **接 AXI**　连接 `S00_AXI`、`s00_axi_aclk` 和低有效复位 `s00_axi_aresetn`，分配基地址。把 `CLK_HZ` 设成实际总线时钟（10–250 MHz），`I2C_HZ` 可设 1–100 kHz。复位应同步释放。
3. **接引脚**　将 `scl`、`sda` 都引出为 **inout**，共地，并确认两线都有合适的上拉。检查模块是否自带上拉或电平转换，核对 FPGA Bank 和模块的 I/O 电压，确保 XSHUT 在工作时为高。[XDC 模板](src/i2c_wyf_v1_0.xdc) 需按开发板填写。
4. **编译应用**　在 SDK 或 Vitis 裸机工程中使用[新版 BSP 驱动](drivers/i2c_wyf_v1_0/src)，加入 [examples/vl53l0x](examples/vl53l0x) 下的 C 和头文件。若 `xparameters.h` 中实例名不同，按实际地址定义 `I2C_WYF_BASEADDR`。已由 BSP 编译的驱动无需再加入应用源文件。

纯 RTL 工程只需 [src](src) 里的三个 `.v` 文件，以 [top](src/top.v) 为入口。所有命令输入与 `clk` 同步，`en` 上升沿锁存参数，`status[3:0]` 与下表一致。设计面向单主机、7 位寻址、8 位寄存器索引和单字节读写，支持时钟拉伸，未实现多主仲裁或突发传输。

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

## 单次测距

[完整示例](examples/vl53l0x/main.c) 在上电后核对型号 ID，配置新样本中断并清除旧标志。以下片段展示一次成功读数的处理方式。

```c
#include "vl53l0x.h"
#include "xil_printf.h"

int measure_once(UINTPTR base)
{
    u16 mm;
    int rc = VL53L0X_Init(base);
    if (rc != I2C_WYF_OK)
        return rc;

    rc = VL53L0X_ReadSingle(base, &mm);
    if (rc == I2C_WYF_OK)
        xil_printf("Distance: %d mm\r\n", (int)mm);
    return rc;
}
```

[测距函数](examples/vl53l0x/vl53l0x.c) 启动单次测量，等待启动位自清及 `0x13` 的新样本标志，再检查 `0x14[6:3]` 的原始状态。仅接受状态码 11，依次读取 `0x1E` 和 `0x1F`，清除中断成功后才更新输出值。以高字节 `0x01`、低字节 `0x2C` 为例，`(0x01 << 8) | 0x2C` 得到 **300 mm**。

> **验证范围**　示例假定传感器已启动、处于空闲状态且使用整数毫米模式。它演示寄存器访问，未包含 ST 的完整调优、参考校准和测量质量检查。数字仿真与模拟 BSP 可验证协议和数据处理，实际测距精度、板级电气时序和 Vivado 时序收敛仍需在目标板验证。

寄存器流程可对照 [Linux VL53L0X 驱动](https://github.com/torvalds/linux/blob/master/drivers/iio/proximity/vl53l0x-i2c.c) 和 [ST API 原始状态转换](https://github.com/adafruit/Adafruit_VL53L0X/blob/master/src/core/src/vl53l0x_api_core.cpp#L1661-L1782)。

<details>
<summary><strong>上板排查与早期工程资料</strong></summary>

| 现象 | 优先检查 |
| --- | --- |
| STATUS 为 `0x06` | 从机未应答。确认软件填的是 `0x29`，核对供电、XSHUT、引脚和上拉 |
| STATUS 的 bit 3 置位 | 检查哪根线持续为低，确认 SCL 已从旧版 output 改为 inout。排除故障后再发新命令 |
| 软件轮询超时 | 核对 IP 版本、基地址、时钟频率和轮询预算，等 BUSY 清零后再重试 |
| ID 正确但测距无效 | 检查原始测量状态、光学条件和初始化配置。不要把旧 RX 当作新样本 |

[早期 IP 框图](图片/I2C%20IP.png) · [ILA 截图](图片/ila测试.png) · [原理图](图片/schematic_wyf.pdf) · [早期测距串口记录](图片/VL53L0X激光测距结果.png)

这些资料记录的是早期工程，图中的数值和信号层级仅供历史对照。

</details>
