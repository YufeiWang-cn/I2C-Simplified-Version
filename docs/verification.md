# I²C 本地验证报告 · v2.0.4

[项目首页](../README.md) · [英文指南](../README.en.md) · [自动检查记录](https://github.com/YufeiWang-cn/I2C-Simplified-Version/actions/workflows/test.yml)

本次在 Windows 主机上完成打包清单检查、10 组 RTL 仿真、AXI 示例正反例、C 回归、7 系列逻辑综合、Tcl 脚本检查和监视器测试。所有列出的本地检查均通过。**Vivado 实现、Vitis 下载、板级中断及测距精度尚待实物验证。**

## 复现

在仓库根目录执行。[工作流](../.github/workflows/test.yml)定义了 Ubuntu 上的检查步骤。本报告记录 v2.0.4 在 Windows 主机上的验证结果，在线检查请以对应提交的运行记录为准。

```bash
python3 tests/run.py --vcd
yosys -s tests/hardware/synth.ys
tclsh tests/hardware/vivado_smoke.tcl
tclsh tests/hardware/examples_smoke.tcl
node tests/monitor/protocol.test.js
python3 tests/docs.py
```

只跑引脚与 AXI 仿真可用 `python3 tests/run.py --suite rtl`，只跑 C 回归可用 `python3 tests/run.py --suite firmware`。

运行 `python3 tests/run.py --suite firmware --sanitize` 可对固件和 ST 核心检查整数除零和移位位数。Linux 使用 GCC 和 `libubsan`，Windows 的 MinGW 版本在触发异常时直接中止。完整 Git 克隆还可运行 `python3 tests/docs.py --history`，用 Git 对象核实历史目录和 IP 封装修订号。下载的源码包没有 Git 历史，直接使用上面的命令即可。

本地工具版本为 Python 3.10.9、Icarus Verilog 13.0、GCC 8.1.0、YoWASP Yosys 0.72、Tcl 8.6.12 和 Node.js 24.24.0。未安装 Vivado/Vitis。Tcl 脚本在本地通过 Python 的 `tkinter.Tcl()` 运行。`--vcd` 可省略，添加后会写出 `build/i2c.vcd`。

## 阶段一 · 错误回归

| 检查 | 触发条件与通过标准 | 结果 |
| --- | --- | --- |
| [AXI 通道](../tests/hardware/axi_tb.sv) | AW 和 W 分开抵达、写掩码、读写反压。响应挂起时数据稳定，同一命令只发起一次 | 通过 |
| 地址范围 | 窗口内非法地址、未对齐访问、长度越界、跨 `0xFF` 启动返回 SLVERR，不误触发其他命令 | 通过 |
| [线路异常](../tests/hardware/burst_tb.sv) | 发送 1、重复起始前或末字节 NACK 时强拉 SDA。报告线路错误，整块 RX 保留原值 | 通过 |
| [测距运算](../tests/firmware/test_sensor.c) | 参考 SPAD 速率恰好等于阈值、最后一次轮询才就绪、前次状态残留、环境光定点数溢出边界 | 通过 |
| 异常寄存器 | 模拟器成功应答但返回异常参考 SPAD 数、VCSEL 周期或超时编码，初始化返回错误，不进入正常测距 | 通过 |
| 参考 SPAD 位图 | 不使用缓存时只统计有效的 44 位。仅末字节为 `0x0F` 应返回 4 个孔径型 SPAD | 通过 |
| 校准质量 | 50 次采样中，40 个有效且落入中位数 ±20 mm 的样本可通过。只有 39 个，或有效但剔除离群点后仅余 39 个，均拒绝保存 | 通过 |
| 偏移量 | 检查 ±500 µm、±125 µm 半步舍入、量程边界、越界拒绝、TCC 恢复、寄存器读回以及参数冷启动重载 | 通过 |
| 目标丢失 | 中值、均值、EMA、Kalman 等模式下，短暂无效保留历史，连续 5 次无效后新读数不受旧目标影响，另一通道独立运行 | 通过 |
| 灰靶小数 | 有效 SPAD 均值为 32.5 或 32.99609375 时按 33 计算，`xtalk_q16=1059`。均值为 32.49609375 时按 32 计算，`xtalk_q16=1093` | 通过 |
| 串扰寄存器 | 接受 8、524287。拒绝 0、7、524288、529073，保持补偿关闭，不写入截断值。对最后一次写注入 NACK，检查缓存回滚、输出参数和首个总线错误 | 通过 |
| [阈值表达式](../tests/firmware/test_calibration_thresholds.c) | 先用默认值，再用容差 `10+10`、最少样本数 `32\|8` 编译，分别测试白靶和灰靶。第 40 个样本距中位数 ±20 mm 时接受，±21 mm 时仅余 39 个，拒绝且不覆盖旧参数。另有 4 种越界配置必须编译失败 | 通过 |
| [软件串扰补偿](figures/compensation.svg) | 增益 999 时，100 mm 校正为 160 mm，1200 mm 校正为 1201 mm。检查剩余信号为零或负数、乘积达到 2 的 32 次方、结果 65535 与 65536 的边界和 1/4 mm 模式。连续 4 个无效样本后，新旧两个有效值的均值为 681 mm | 通过 |
| 切换增益 | 在软件模式读参数不应关闭补偿，回到默认增益时恢复器件补偿。写入失败时保留原增益，已有测量错误不被软件信号检查覆盖。检查批量启停恢复和越界率拒绝。增益从 999 切到 1000、读取硬件再切回 999，`xtalk_q16=1093` 对应的两次模型读数均为 1383 mm | 通过 |
| TX 恢复 | [C 驱动测试](../tests/firmware/test_driver.c)在两轮试写和恢复的 12 个位置分别丢弃一次写入，再单独破坏恢复读回，均应报错。[AXI 仿真](../tests/hardware/axi_tb.sv)验证 4 个字恢复后原样发出 16 字节，挂起中断、上次 RX 和总线状态未被自检扰动 | 通过 |
| 逐事务注入 | 从初始化、参考刷新、偏移、串扰到测距，先跑成功路径，再分别在第 1 至 1968 笔事务注入一次 NACK。各次都在对应位置退出，未继续访问总线或误触发恢复 | 通过 |

C 侧以 [寄存器模型](../tests/firmware/sensor_model.c) 驱动实际 ST 核心、平台适配和应用库，控制器驱动另用模拟 MMIO 检查。测试按成功路径动态统计事务数。从 v2.0.3 起，校验通过的新串扰率直接写入。本版默认流程仍有 1,968 个注入点。模型不模拟光子、环境噪声或目标反射率。ST 源码的改动和项目自定阈值见[第三方说明](../third_party/vl53l0x/README.md)。

## 阶段二 · 主机与测距

### 数字仿真矩阵

时钟列使用“输入 MHz / 请求 SCL kHz”。[运行器](../tests/run.py) 通过[工程清单检查](../tests/project.py)解析 [component.xml](../hardware/ip/i2c_wyf/component.xml) 的源文件列表，并检查版本、两个文件集、端口、地址宽度与 BSP 地址参数。封装中的源文件必须在 IP 目录内，综合和仿真清单必须各包含每个 RTL 文件一次。

| 测试平台 | 组合 | 测试重点 | 结果 |
| --- | --- | --- | --- |
| [i2c_tb](../tests/hardware/i2c_tb.sv) | 125 / 100、100 / 100、10 / 73、75 / 100、100 / 400 | 写、读、重复起始、各阶段拒答、拉伸、卡低、复位、SCL 周期和建立保持时间 | 5 / 5 |
| [burst_tb](../tests/hardware/burst_tb.sv) | 125 / 100、100 / 100、10 / 400、100 / 400 | 跨界拦截、连续读写、位序、应答、传输中途干扰、复位后的首次清除、RX 保护 | 4 / 4 |
| [axi_tb](../tests/hardware/axi_tb.sv) | 125 / 100 | 从 AXI 写命令到引脚应答和 RX 回读，覆盖中断屏蔽、确认、忙时恢复和复位 | 1 / 1 |

**独立 RTL 边界**　每组 `burst_tb` 都测试从 `0xFF` 读写 1 字节、从 `0xF0` 读写 16 字节。对长度 2–16 逐一遍历所有跨界起点，合计 120 种地址和长度组合，分别读写共 240 例。非法请求必须保持 IDLE、返回 `0x12`、保留原 RX，且 SCL/SDA 不得出现总线活动。另测地址和长度跨界时的总线清除，确认恢复命令仍有优先权。

恢复测试在每组 `burst_tb` 中分别中断 `0x40`、`0x20`、`0x01`、`0x00`、`0x1F`、`0xAA` 和 `0xFE` 的读取，检查前 9 拍主机不拉低 SDA、STOP 和空闲时间，并验证下一次读操作仍然成功。另测第 5 拍时钟拉伸、第 9 拍释放 SDA 和生成 STOP 时再次卡低。

在 100 MHz 请求 400 kHz 时，[分频器](../hardware/ip/i2c_wyf/rtl/divider.v) 安排低电平 160 拍、高电平 90 拍。以理想上拉和两拍回读同步估算，稳定时钟约为 `100 MHz / 252 ≈ 396.8 kHz`。实际拉伸和 RC 上升时间会进一步影响速率。测试使用数字上拉，时序约束依据 [NXP UM10204](https://www.nxp.com/docs/en/user-guide/UM10204.pdf)。

### 波形和错误结果

[读 ID](timing/read.svg)、[写启动](timing/write.svg)、[连续读](timing/burst.svg) 和[总线清除](timing/clear.svg) 的 SVG 由 [timing.py](../tests/hardware/timing.py) 解码引脚记录并逐文件比对。默认 125 MHz 仿真读 ID 时，在 711.204 µs 看到 `state=0`、`status=2` 和 `data_rd=EE` 同时生效。12 字节结果块末尾为 `01 2C`，共 14 个 ACK 和 1 个 NACK。

| 注入场景 | 期望结果 |
| --- | --- |
| 读 `0x40` 中途复位，恢复时先读到 1，下一位又为 0 | 主机释放 SDA 满 9 拍，独立生成 1 次 STOP，首次清除返回 `STATUS=0x02` |
| 两线已空闲时请求清除 | 不产生时钟或 STOP，`STATUS=0x02` |
| 从机拒答，正常发出 STOP | `0x06`，驱动返回 -3 |
| SCL 一直被拉低，约 10 ms 未能完成当前相位 | `0x0A`，驱动返回 -4 |
| 9 个清除时钟后 SDA 仍低 | `0x12`，驱动返回 -6 |

[驱动测试](../tests/firmware/test_driver.c) 覆盖 1–16 字节打包、版本、超时、异步收发及示例中断处理逻辑。[平台测试](../tests/firmware/test_platform.c) 对照大端转换与首个错误。双路测试检查独立状态、滤波历史和故障隔离。应用按默认、双路、偏移、串扰和已保存参数五种配置做编译检查。另有七个反例要求编译器明确拒绝，包括模式拼错、模式越界、采样间隔为负或超出微秒计数上限、白靶距离为零、串扰缺少偏移参数以及灰靶距离未设置。项目 C 代码使用严格 C99，ST 宏使用 GNU99。

中断测试把完成事件放在 START 与解除屏蔽之间，检查其保留与确认。另模拟完成后未收到中断和控制器持续忙，验证两种超时均不回填旧距离、不重发命令。详见[中断排查](../software/apps/irq/README.md)。

### 从校准参数到故障记录

[应用测试](../tests/firmware/test_ranging_app.c)链接[测距入口](../software/apps/ranging/main.c)和寄存器模型。每种模式都启动新进程，前一轮串口打印的参数经核对后写入 `build/saved_profile.h`，再编译下一种模式。模型用整数毫米模拟偏移后的读数，半毫米向上取整。这组应用测试使用默认增益，只检查串扰参数写入和恢复。软件补偿单独在第一阶段验证。对默认 100 ms 和宏表达式 `50+50` 运行相同测试。每轮等待必须为 100000 µs，两份串口记录逐字节相同。

1. **白靶**　100 mm 靶距，99 和 100 mm 各 25 次，预期得到 +500 µm。
2. **灰靶**　重载偏移后模拟 600 mm 靶距和 560 mm 读数，模型的有效 SPAD 数为 32.0，预期保留偏移并得到 `xtalk_q16=1093`。
3. **双路冷启动**　0 路首次探测超时，成功清除一次总线并重载参数。1 路独立初始化。0 路从 100 mm 经 5 个无效样本恢复到 900 mm，原始和滤波读数均为 900 mm。
4. **故障与导出**　0 路遇到 NACK 后停止，1 路再输出两次 300 mm，随后也注入 NACK。将 `build/ranging-uart.log` 每 17 个字符分块送入浏览器模拟串口，逐行比较下载的 `build/ranging-monitor.csv`。预期共 24 个样本，其中 5 个无效，另有 2 条就绪、2 条故障记录。

安装 Playwright 和 Chromium 后，在同一工作区依次运行以下命令。使用系统 Chrome 时可设置 `CHROME_BIN` 指向其可执行文件。

```bash
python3 tests/run.py --suite firmware --sanitize
node tests/monitor/browser.test.cjs build/ranging-uart.log
```

### 逻辑综合

[综合脚本](../tests/hardware/synth.ys) 对 `i2c_wyf_v2_0` 执行 `synth_xilinx -family xc7 -flatten`。本次 Yosys 的 `check -assert` 报告 0 个问题，`select -assert-count 2 t:IOBUF` 通过。工具提示对三态逻辑支持有限，需在 Vivado 实现后再核对两个双向引脚。该检查不包含 PS、互连、布局布线和板级时序。

## 阶段三 · 工程与监视器

- [脚本检查](../tests/hardware/vivado_smoke.tcl) 在 Tcl 解释器中记录命令和实参，核对单路 100 kHz 和双路 400 kHz 的端口、IRQ、基址及导出命令。覆盖 4 个非法输入及 18 个构建异常，包括时钟缺失或周期错误、触发器覆盖不全、缺少受约束的建立或保持路径、无效或负裕量，均须阻止导出 XSA。实际 Vivado 命令行为待验证，参见 [AMD UG835](https://docs.amd.com/r/2022.2-English/ug835-vivado-tcl-commands/launch_runs)。
- [示例脚本](../tests/hardware/examples_smoke.tcl) 检查独立仿真和 JTAG 的 AXI 操作，验证读回值不受十六进制大小写影响、失败能上报、无关事务得到保留。10 种场景涵盖恢复写静默丢失、恢复写入或读回失败以及初次测试和恢复同时失败。两次都失败时保留原错误和恢复原因。另用 Icarus 运行 [AXI 示例](../hardware/ip/i2c_wyf/example_designs/bfm_design/i2c_wyf_v2_0_tb.v)，正常读回必须成功，注入 `X` 则必须失败并报告读回不匹配。
- [串口协议测试](../tests/monitor/protocol.test.js) 检查跨块拆行、超长行、旧格式、双通道、无效状态、异常值拒绝和 CSV 空字段、故障阶段、采样序号与事件保留上限。两种格式的无效行若携带零状态码，均不得写入 CSV、消耗采样序号或清除恢复标记。
- [浏览器测试](../tests/monitor/browser.test.cjs) 使用无界面 Chrome 和模拟串口，验证双路演示、暂停、切换、CSV 下载、378 像素宽度、分块接收、清空半行、首条采样自动选路、双路故障隔离、恢复和断开。暂停期间分别注入无效、故障和重新就绪消息，再发送有效样本。确认状态提示立即更新、曲线和计数仍冻结，恢复显示后再刷新读数。检查实际画布路径，原始和滤波曲线均不能跨过无效样本或故障连线。清空或重连时检查距离和计数能否立即归零或留空。即使在下一帧前收到初始化失败消息，也应能单独导出故障。手动选中空通道，注入另一通道的异常、恢复及无法解析的帧，核对本路提示、设备日志和 CSV，切换通道应自动解除暂停。省略命令末尾的日志路径可单独测试监视器。预览保存在 `build/monitor-preview.png`。
- [文档检查](../tests/docs.py) 逐级核对路径大小写、锚点、历史提交、命令入口、监视器页面的脚本和样式表，检查双语 README、校准指南、验证报告、结构图和监视器页面的版本号是否一致，核对 Release 地址、SVG、PNG、图集、XDC、串口格式与 Vitis 导入清单，并编译 README 的 C 示例。此检查不需要访问外部网站。

## 实板验收清单

以下项目尚未打勾。建议记录板卡和传感器版本、上拉阻值、供电、工具版本与提交号，保留原始 CSV、ILA 和报告。

- [ ] 运行单路 `project` 和双路 `build`，通过 BD 验证、DRC 和时序检查，核对 IOBUF、IOSTANDARD、XSA 和生成的 `xparameters.h`。逐项检查 `io.rpt`、`clocks.rpt`、`coverage.rpt`、`timing.rpt` 和 `drc.rpt`，核实未约束端点与时钟覆盖。
- [ ] 用 100 kHz 先读回 `VERSION=0x00020000` 和型号 `0xEE`，示波器检查 SDA/SCL 电平与上升时间，再测 400 kHz。
- [ ] 在 Vitis 下载单路、双路和[中断示例](../software/apps/irq/README.md)，确认中断能触发和撤销，并用独立串口终端核对监视器数据。
- [ ] 固定靶材、照度和距离，分别记录有效率、原始值偏差、滤波延迟和重复性。分模块执行[标靶校准](calibration.md)，比较冷启动、参数恢复和最终盖板下的结果。
