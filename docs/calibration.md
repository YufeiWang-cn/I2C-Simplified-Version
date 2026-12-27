# VL53L0X 上板与校准指南 · v2.0.4

[返回 README](../README.md) · [板端配置](../software/apps/ranging/board_config.h) · [示例入口](../software/apps/ranging/main.c) · [初始化实现](../software/lib/vl53l0x/vl53l0x.c)

**首次上板保持 `WYF_RANGE`，先确认距离会随目标移动而变化。** 裸模块出厂已有参考信息和偏移。只有装好最终光学组件并摆好标靶后，才进入专用校准模式。双模块接线和逐颗校准见第 5 节。请直接使用下表中的模式名，拼错时编译将失败。

| `WYF_MODE` | 启动前的准备 | 成功后串口输出 |
| --- | --- | --- |
| `WYF_RANGE`（默认） | 可选加载本机校准参数 | 循环输出传感器编号、原始距离和滤波距离 |
| `WYF_OFFSET` | 放好白靶，核对 `WYF_OFFSET_MM`，默认 100 mm | 一行带偏移的 `#define WYF_PROFILE`，随后退出 |
| `WYF_XTALK` | 载入同一颗传感器的偏移参数，放好灰靶，填写 `WYF_XTALK_MM` | 一行包含偏移和串扰补偿的 `#define WYF_PROFILE`，随后退出 |

## 1 上电与首读

- 将 SCL、SDA 分别连接到双向开漏端口，确认有上拉、共地，传感器供电稳定后让 XSHUT 保持高电平。检查模块原理图和 FPGA Bank 电压。模块 VIN、排针电平和传感器内部 I/O 电压可能不同。
- ST 的 `DataInit` 默认使用 1.8 V I/O 配置。若硬件要求传感器侧使用 2.8 V，在应用的编译器预处理选项中加入 `USE_I2C_2V8`，确保它对 `vl53l0x_api.c` 生效。此选项不能替代硬件电平转换。参见 [ST 数据手册 §2.4、§3.9 和 §5.2](https://www.st.com/resource/en/datasheet/vl53l0x.pdf)。
- 按 [README 的工程清单](../README.md#接入开发板) 添加文件。检查 IP 时钟、地址映射、串口和 BSP 的 `usleep`。示例用轮询，无须接 GPIO1。每条独立总线连接一颗默认 7 位地址为 `0x29` 的传感器，同一时间只允许一个调用者。
- **每次重启应用前也要复位传感器。** 给模块重新上电，或由板级逻辑先拉低再释放 XSHUT。仅复位 CPU 或重新下载 ELF 可能让传感器保留上次运行的状态。示例不操控 GPIO，读 ID 前留出 5 ms 启动时间。

首次编译不要定义 `WYF_PROFILE`。程序先检查 AXI IP 的版本寄存器，再读取模块 ID。随后读取 NVM、加载调优设置、选择参考 SPAD，执行 VHV 和相位校准。串口显示 `ready` 表示该路初始化成功。以下距离仅用于演示输出格式。

```text
sensor=0 ready ID=0xEE recovered=0
sensor,raw_mm,filtered_mm
0,300,300
0,304,302
0,301,301
sensor=0 invalid RangeStatus=2
0,305,303
```

`raw_mm` 是 ST 已应用当前校准、通过有效性检查的距离，`filtered_mm` 是在此基础上做时间滤波的结果。无效测量只打印诊断。若要统计无效率，请保留完整串口日志或使用[监视器导出 CSV](../README.md#实时曲线与导出)，只截取三列数字行会漏掉无效样本。统计时只计算有采样序号的行，排除设备事件。

每路单独统计连续无效次数。连续 1–4 次无效时保留该路历史，中途恢复有效会重置计数。达到 5 次时清空该路滤波历史，下一次有效读数直接作为新的起点。I²C 通信故障会停用该通道，需排障后重新初始化。

### 采样和滤波

[board_config.h](../software/apps/ranging/board_config.h) 中的 `WYF_SAMPLE_GAP_MS` 默认值为 100。每轮顺序读完所有可用传感器，程序再等待这段时间。设为 0 可取消额外等待。**实际采样周期还包含每颗传感器的 33 ms 测量预算、I²C 传输和串口输出时间。**

| `WYF_FILTER_MODE` | 主要参数 | 行为 |
| --- | --- | --- |
| `VL53L0X_FILTER_MEDIAN`（默认） | `WYF_FILTER_WINDOW=5`，取 1–15 的奇数 | 取窗口中位数，适合抑制孤立跳点 |
| `VL53L0X_FILTER_MEAN` | `WYF_FILTER_WINDOW`，1–15 | 滑动平均，窗口越长响应越慢 |
| `VL53L0X_FILTER_EMA` | `WYF_EMA_PERMILLE=250`，1–1000 | 指数平滑，默认新样本权重 25% |
| `VL53L0X_FILTER_KALMAN` | `WYF_KALMAN_Q_MM2=4`、`WYF_KALMAN_R_MM2=25`，各为 1–65535 mm² | 一维随机游走模型，Q 为每次采样的过程噪声方差，R 为观测噪声方差 |
| `VL53L0X_FILTER_OFF` | 无 | 保留三列格式，两个距离值相同 |

窗口未满时仅使用已有的有效读数。样本数为偶数时，中位数取中间两项的平均值，结果四舍五入到毫米。若要在自己的程序中使用滤波，先调用 `VL53L0X_Open`，再用 `VL53L0X_SetFilter` 选定配置。新开的上下文默认关闭滤波，示例的 `main.c` 会主动启用上表所选模式。更改滤波配置或成功完成标靶校准后，历史会清空。

## 2 白靶偏移校准

使用最终装配状态，在较暗环境放置约 **88% 反射率白靶**，建议距传感器 100 mm。靶面正对传感器、覆盖视场并保持静止。若受结构限制需要调整距离，选取测距曲线的线性区，并填入实际量得的靶距。参见 [ST UM2039 §2.5.1](https://www.st.com/resource/en/user_manual/um2039-world-smallest-timeofflight-ranging-and-gesture-detection-sensor-application-programming-interface-stmicroelectronics.pdf#page=7)。

1. 在 [board_config.h](../software/apps/ranging/board_config.h) 将 `WYF_MODE` 设成 `WYF_OFFSET`，核对 `WYF_OFFSET_MM`。此模式忽略旧配置，重新选择参考 SPAD。
2. 重新编译，传感器硬复位后运行。默认串口提示为 `White target at 100 mm. Keep still.`。**采样立即开始，无须按键确认。**
3. 把串口中以 `#define WYF_PROFILE` 开头的**整行**复制到配置头文件的预留注释下方。若已有参数，先单独备份，再替换旧行。保存时记录传感器、盖板和校准条件。
4. 将 `WYF_MODE` 改回 `WYF_RANGE`，重新编译、复位并复测。裸模块没有额外盖板且表现正常时，可在此结束。

**如何核对偏移量**　程序用实际靶距减去入选样本的平均距离，结果按 250 µm 的寄存器步长取最近值，恰好半步时向远离零的方向取整。例如实际靶距为 100 mm，均值为 99.5 mm 时应保存 `+500` µm，均值为 100.5 mm 时应保存 `-500` µm。该步长只表示参数分辨率，实际精度请用独立的标靶测量确认。

### 两种标靶校准如何筛选样本

偏移和串扰校准都直接调用 [ST 核心中的采样逻辑](../third_party/vl53l0x/core/src/vl53l0x_api_calibration.c)，独立于串口显示滤波。每轮采集 50 次，先保留 `RangeStatus == 0` 的样本，再求这些距离的中位数。默认仅对中位数 **±20 mm** 内的样本求均值，且最终至少要有 **40 个**。串扰计算中的信号强度、有效 SPAD 数和距离来自同一批入选样本。

有效 SPAD 数是带 8 位小数的 Q8.8 值。串扰校准先按原始精度累加，再将入选样本的均值舍入到最近的整数，半数向上取整。例如每次读回 `0x20FF`（32.99609375）时，计算串扰使用 33 个 SPAD。这是测量时的有效 SPAD 数，与参数中的参考 SPAD 数 `spads` 含义不同。

例如，50 次中有 4 次无效、6 次超出窗口，还剩 40 次，可以继续计算。再少 1 次就会失败。若发生 I²C 错误或 ST 测量调用失败，即使先前已有 40 个有效样本，也会立即终止。失败时不会打印新参数。

这些是本项目针对静止标靶选取的默认值，不能识别始终摆错位置的标靶。需要调整时，在**编译 `vl53l0x_api_calibration.c` 的预处理器选项**中定义 `VL53L0X_CAL_MIN_VALID`（1–50）和 `VL53L0X_CAL_TOLERANCE_MM`（0–65535），再重新编译 ST 核心。这两个宏支持整数常量表达式。例如 `VL53L0X_CAL_TOLERANCE_MM=10+10` 的窗口为 ±20 mm，正负两端均包含在内。仅编辑供 `main.c` 使用的 `board_config.h` 不会改变这两个阈值。

## 3 最终盖板的串扰校准

保留刚得到的偏移参数。换成约 **17% 反射率灰靶**，在最终盖板和固定气隙下，用普通测距模式从近到远记录多组实际距离和 `raw_mm`。选择测距曲线开始明显低于实际距离、仍随靶距增加且读数稳定的区间。不要用已经回落或频繁报无效的区间。不同装配的最佳距离会变，代码没有预设通用距离。参见 [ST UM2039 图 4 和 §2.6.3](https://www.st.com/resource/en/user_manual/um2039-world-smallest-timeofflight-ranging-and-gesture-detection-sensor-application-programming-interface-stmicroelectronics.pdf#page=9)。

1. 将灰靶固定在选定位置，给 `WYF_XTALK_MM` 填入**尺量的真实毫米数**，将 `WYF_MODE` 设成 `WYF_XTALK`。白靶和灰靶两种模式只接受 1–2000 mm 的整数目标距离。串扰模式缺少 `WYF_PROFILE` 或保留默认距离 0 时，编译会报错。
2. 重新编译、复位并运行。程序加载偏移，关闭旧串扰补偿，打印灰靶距离提示后自动采样。计算结果必须能写入器件的 Q3.13 寄存器。若串扰率低于一个寄存器步长或大于等于 8 MCPS，程序报告失败，不启用新补偿。请核对曲线、靶距和环境。
3. 用串口输出的新 `#define WYF_PROFILE` 替换旧行，切回 `WYF_RANGE`，重新编译并冷启动。用相同的靶面和距离重新记录校正后读数，保留校正前后数据以便比较。

### 非默认线性增益下的串扰补偿

正常上板保持默认线性增益 **1000** 即可。此时启用的补偿由器件完成。以下说明面向直接调用 [ST API](../third_party/vl53l0x/core/inc/vl53l0x_api.h) 修改线性增益的应用。

使用其他增益并启用串扰补偿时，器件的补偿寄存器置零，由软件计算校正距离。以增益 999 为例，先按增益调整距离，再从信号速率中扣除“每个 SPAD 的串扰率 × 有效 SPAD 数”。用增益调整后的距离乘输入信号速率，除以剩余信号速率，得到校正距离。串扰率与 SPAD 数相乘、距离与信号速率相乘时均使用 64 位中间值。

**切换增益时怎样核对参数？** 例如 `xtalk_q16=1093`，器件以 Q3.13 保存为 136，读回换算成 Q16.16 为 1088。若寄存器与原参数量化后的值一致，查询不会丢掉软件缓存的低 3 位。再次使用软件补偿时仍按 1093 计算。批量恢复参数时，补偿开关和补偿率一起恢复。

![信号为 4 MCPS 时，扣除 1.5 后可得到 160 mm，扣除 4.5 时无法计算有效距离](figures/compensation.svg)

若剩余信号不大于零，或结果超出当前单位下的 16 位范围，正常完成测量的样本会报告 `RangeStatus=2`。已有的器件错误仍按原状态处理。`VL53L0X_Sample` 返回 `VL53L0X_INVALID_RANGE`，不改写调用者的输出结构。示例只打印诊断消息，该样本不参与滤波，下轮继续测距。图中的数字来自寄存器模型，不能用来推算实物精度。

## 4 参数保存和温度变化

`WYF_PROFILE` 是按顺序初始化 [VL53L0X_Profile](../software/lib/vl53l0x/vl53l0x.h) 的 C 宏。

| 字段 | 解释 |
| --- | --- |
| `spads` | 启用的参考 SPAD 数量，非孔径型 3–12，孔径型 3–32 |
| `aperture` | 0 表示非孔径型，1 表示孔径型 |
| `offset_um` | 带符号的绝对偏移量，范围 −512000 至 511000 µm，须为 250 µm 的整数倍。超出范围时校准失败。恢复时不要再叠加出厂值 |
| `xtalk_q16` | Q16.16 MCPS 原始整数。保存配置可填 0 关闭补偿，非零范围为 8–524287。新校准只接受该非零范围，通过检查后才写入寄存器 |

示例把参数编入应用，掉电后随固件恢复，不会写传感器的 NVM 或自动写开发板 Flash。产品已有非易失存储时，可按传感器和装配版本保存这些字段，启动时调用 `VL53L0X_Open(&ctx, base, &saved)`。单模块兼容接口为 `VL53L0X_InitWithProfile(base, &saved)`。重新做偏移后，先前的串扰参数自动失效。

每次启动都重新做温度相关的 VHV 和相位校准。若运行温度相对上次参考校准变化超过 **8 °C**，在两次测量之间调用 `VL53L0X_Refresh(&ctx)`，单模块兼容接口为 `VL53L0X_RefreshReference(base)`。温度判断由板端应用负责。更换模块、盖板或气隙后应重新做整机校准。参见 [ST UM2039 §2.4](https://www.st.com/resource/en/user_manual/um2039-world-smallest-timeofflight-ranging-and-gesture-detection-sensor-application-programming-interface-stmicroelectronics.pdf#page=6)。

## 5 两颗传感器分别校准

示例使用两路独立的 AXI I²C IP 和两组 SCL/SDA，各自上拉。两颗传感器都保留地址 `0x29`。**不要把同地址的两颗模块直接并到同一总线上。** 程序没有实现通过 XSHUT 逐颗改地址。

先从 Vivado Address Editor 和 BSP 的 `xparameters.h` 核对两个基地址。建议先逐颗完成第 2、3 节，再启用双路测距。以下宏名以 BSP 实际生成结果为准。

| 操作 | `I2C_WYF_BASEADDR` 指向 | 校准参数 |
| --- | --- | --- |
| 校准第 0 颗 | IP 0 | 用 `WYF_PROFILE` 完成白靶和可选的灰靶校准，备份最终整行 |
| 校准第 1 颗 | 暂时改为 IP 1 | 再次运行白靶模式。把第 1 颗的结果临时放入 `WYF_PROFILE`，完成可选的灰靶校准 |
| 双路测距 | 恢复 IP 0 | 恢复第 0 颗的 `WYF_PROFILE`。将第 1 颗最终输出的宏名改为 `WYF_SECOND_PROFILE`，保留其余字段 |

**专用校准模式只访问 `I2C_WYF_BASEADDR`。** 即使定义了 `WYF_SECOND_BASEADDR`，校准时也不会切换设备或使用 `WYF_SECOND_PROFILE`。校准程序输出的宏名始终为 `WYF_PROFILE`，故障行的编号始终为 0。每次切换设备时请按物理模块记录结果。

切回 `WYF_RANGE` 后，确认双路 XSA 和 BSP 已生效。在配置头文件中删去 `WYF_SECOND_BASEADDR` 定义前的 `//`，或在应用预处理器中配置同名宏。若默认 IP 0 基地址正确，可省略第一行。

```c
#define I2C_WYF_BASEADDR     XPAR_I2C_WYF_0_S00_AXI_BASEADDR
#define WYF_SECOND_BASEADDR XPAR_I2C_WYF_1_S00_AXI_BASEADDR
```

两路基地址相同会在启动时被拒绝。任一路均可不提供校准参数，该路将重新选择参考 SPAD 并保留出厂偏移。每颗传感器使用独立的 `VL53L0X_Context` 和滤波历史，依次执行单次测量。某一路初始化或运行时发生总线故障，另一条可用通道会继续测量。串口数据行的首列分别为 0 和 1。

## 6 排查失败阶段

串口的 `rc` 是本项目返回码，`ST` 是底层 API 状态，两者的数值空间不同。例如 `sensor=0 failed at single range (rc=-3, ST=-20). Check setup and reset.` 表示第 0 颗传感器在单次测距时收到 I²C NACK。收到总线故障、超时或校准失败后，先排除问题，再硬复位受影响的传感器并重新初始化。

| 现象 | 处理 |
| --- | --- |
| `IP version`、`rc=-8` | 检查 AXI 基地址、比特流和 BSP。IP 2.0 要求偏移 `0x2C` 读回 `0x00020000`，不匹配时不会探测传感器 |
| `model ID`、`rc=-10` 或 `rc=-3` | 检查 XSHUT、供电、上拉、地址和寄存器 `0xC0`。正确 ID 为 `0xEE`，`rc=-3` 表示 NACK |
| `recovered=1`、`bus recovery`、`rc=-4` 或 `rc=-6` | 仅在首次读 ID 遇到硬件总线超时或线路错误时，尝试一次总线清除，成功后重读一次 ID。`recovered=1` 表示该路已经恢复并初始化成功。反复出现时应检查线路 |
| `rc=-5` | 软件轮询超时，硬件可能仍在工作。程序不会自动重发命令 |
| `StaticInit`、`rc=-11` | 检查 NVM 访问、传感器是否确实复位和芯片型号。若发生 I²C 错误，优先保留其返回码 |
| `StaticInit`，`rc=-16, ST=-50` | 若 NVM 的参考 SPAD 数量越界，初始化会停止。先确认是 VL53L0X，硬复位并复读 NVM，检查总线是否读到全 0 或全 1。不要跳过检查强行测距 |
| `rc=-17, ST=-4` | 参数无效。若在初始化时出现，检查页 0 的 VCSEL 周期（`0x50`、`0x70`）和超时编码（`0x51–0x52`、`0x71–0x72`）。异常值可能出现在设备已 ACK 的传输中 |
| `SPAD management`、`ST=-50` | 移开紧贴窗口的高反光物体，检查盖板和污渍 |
| `VHV/phase`、`rc=-11` | 检查电源、时钟、设备就绪和中断清除路径 |
| `rc=-13` | 中断未能清除。复核总线写入和中断状态 |
| `rc=-14` 或 `rc=-15` | 未初始化、实例不符、缺少偏移校准或参数超出设备范围 |
| `xtalk target (rc=-16, ST=-6)` | 灰靶采样或补偿率未通过检查。保留之前的参数，复核信号、有效样本数和靶距。冷启动后重新初始化 |
| `rc=-16` | 校准保留的样本不足、测量出错、参考 SPAD 异常或参数不可用。核对标靶条件并保留上一次有效参数 |
| `failed at filter configuration` | 检查滤波模式和参数，尤其是中值窗口必须取奇数 |
| `sensor=0 invalid RangeStatus=…` | 本次读数不发布，下次继续采样。1 表示 Sigma 超限，2 表示信号检查失败，−1 表示没有可用的样本状态。检查环境光、反射率和距离 |

板上验收时，建议在近、中、远多个实测位置记录至少一组样本。按传感器编号分别比较 `raw_mm` 的均值偏差、读数离散程度和无效比例，再比较 `filtered_mm` 的波动和响应延迟。断电重启后再次检查参数恢复。是否通过应由实际使用场景的误差要求决定。
