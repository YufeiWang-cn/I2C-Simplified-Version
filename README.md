# FPGA I²C Master · VL53L0X 激光测距

[![RTL and driver tests](https://github.com/YufeiWang-cn/I2C-Simplified-Version/actions/workflows/test.yml/badge.svg?branch=main)](https://github.com/YufeiWang-cn/I2C-Simplified-Version/actions/workflows/test.yml)
**Verilog** · **AXI4-Lite** · **Zynq-7000** · **C99** · **STSW-IMG005**

用一笔寄存器读取看懂 FPGA 上的 I²C。处理器只需给出器件地址 `0x29` 和寄存器 `0xC0`，主机就会依次发出写地址、寄存器索引、重复起始和读地址。VL53L0X 复位后的型号 ID 应为 **`0xEE`**。

![读取型号 ID，在线上依次传输 0x52、0xC0、重复起始、0x53 和 0xEE，主机发出 NACK 后停止](docs/timing/read.svg)

**读图提示**　蓝线是 SCL，绿线是 SDA，紫色列是每个字节后的第 9 个时钟。图中的 `Sr` 让主机在同一笔事务内从写切换到读。最后的 `N` 由主机发出，表示只读一个字节，属于正常结束。

[运行仿真](#运行仿真) · [总线时序](#总线时序) · [接入开发板](#接入开发板) · [寄存器表](#寄存器表) · [初始化与校准](#初始化与校准) · [标靶操作指南](docs/calibration.md) · [旧版迁移](代码备份/README.md)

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
| [AXI 驱动](tests/c/test_driver.c) 与 [ST 平台层](tests/c/test_platform.c) | 检查寄存器访问、大端字节序、边界及首个总线错误 |
| [VL53L0X 集成测试](tests/c/test_sensor.c) | 实际运行 ST 核心，用[寄存器模型](tests/c/sensor_model.c)验证初始化、50 次采样校准、参数恢复、无效样本和超时 |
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
4. **编译应用**　在 SDK 或 Vitis 的裸机应用中加入下表的源文件和头文件目录。若 `xparameters.h` 中实例名不同，按实际地址定义 `I2C_WYF_BASEADDR`。确认 BSP 的标准输出已绑定串口。

| 模块 | 加入编译的文件 | Include 目录 |
| --- | --- | --- |
| [AXI 驱动](drivers/i2c_wyf_v1_0/src) | BSP 已包含时无需重复加入，否则加入 `i2c_wyf.c` | `drivers/i2c_wyf_v1_0/src` |
| [测距与平台适配](examples/vl53l0x) | `main.c`、`vl53l0x.c`、`vl53l0x_platform.c` | `examples/vl53l0x` |
| [ST API 1.0.2](third_party/vl53l0x) | `third_party/vl53l0x/core/src` 下全部 5 个 `.c`，使用 GNU C99 | `third_party/vl53l0x/core/inc` |

不要把 `tests/c` 下的模拟 BSP 加入板端工程。ST 核心默认按 1.8 V I/O 配置。只有确认**传感器侧**使用 2.8 V I/O 时，才对整个应用定义 `USE_I2C_2V8`，详见[接线与首启检查](docs/calibration.md)。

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

## 初始化与校准

**首次上板保持默认 `WYF_RANGE` 即可。** 让 XSHUT 保持高电平，先给模块上电或硬复位，再启动程序。串口显示 `VL53L0X ready` 后，程序会循环执行单次测距，只在 ST 返回有效样本时打印毫米数。

```mermaid
flowchart LR
    A["上电 · ID 0xEE"] --> B["DataInit + StaticInit"]
    B --> C{"有本机参数？"}
    C -->|无| D["参考 SPAD 校准"]
    C -->|有| E["恢复 SPAD 数量与类型"]
    D --> F["VHV + 相位校准"]
    E --> F
    F --> G["应用偏移与串扰参数"]
    G --> H["33 ms 预算 · 单次测距"]
```

[初始化代码](examples/vl53l0x/vl53l0x.c) 从器件 NVM 读取参考信息，加载 ST 调优表，配置数据就绪中断和测量质量检查。没有用户参数时保留出厂偏移、关闭串扰补偿。即使恢复了参数，每次冷启动也会重做温度相关的 VHV 和相位校准。

| [board_config.h](examples/vl53l0x/board_config.h) 的 `WYF_MODE` | 适用场景 | 程序行为 |
| --- | --- | --- |
| `WYF_RANGE` | 首次上板或正常使用 | 自动初始化，循环测距，可加载本机 `WYF_PROFILE` |
| `WYF_OFFSET` | 已摆好白色参考靶 | 默认 100 mm，采集 50 次，输出带偏移的参数 |
| `WYF_XTALK` | 已装最终盖板，完成偏移校准 | 按实测灰靶距离采集 50 次，输出包含串扰的参数 |

**[按步骤完成白靶、灰靶校准并保存参数 →](docs/calibration.md)**　两项校准都要先摆好标靶再启动。把串口输出的一行 `#define WYF_PROFILE ...` 保存进配置头文件，切回 `WYF_RANGE` 后重新编译。示例不写传感器 NVM，也不会自动写开发板 Flash。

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

<details>
<summary><strong>上板排查与早期工程资料</strong></summary>

| 现象 | 优先检查 |
| --- | --- |
| STATUS 为 `0x06` | 从机未应答。确认软件填的是 `0x29`，核对供电、XSHUT、引脚和上拉 |
| STATUS 的 bit 3 置位 | 检查哪根线持续为低，确认 SCL 已从旧版 output 改为 inout。排除故障后再发新命令 |
| 软件轮询超时 | 核对 IP 版本、基地址、时钟频率和轮询预算，等 BUSY 清零后再重试 |
| ID 正确但测距无效 | 查看串口的 `RangeStatus` 和失败阶段，按[故障表](docs/calibration.md)检查光学条件或重新复位 |

[早期 IP 框图](图片/I2C%20IP.png) · [ILA 截图](图片/ila测试.png) · [原理图](图片/schematic_wyf.pdf) · [早期测距串口记录](图片/VL53L0X激光测距结果.png)

这些资料记录的是早期工程，图中的数值和信号层级仅供历史对照。

</details>
