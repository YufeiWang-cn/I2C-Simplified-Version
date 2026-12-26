# 工程图集

[返回项目首页](../README.md) · [完整上板流程](../README.md#接入开发板) · [标靶校准](../docs/calibration.md)

按接线、时序和调试顺序阅读。除监视器的演示截图外，所有图均为可缩放的 SVG，点击可单独查看。蓝色和绿色分别表示时序图里的 SCL 和 SDA，紫色标记每个字节后的应答位。

## 从板卡接到传感器

![PYNQ-Z1 的 Arduino 数字口 D8 接 SCL，D9 接 SDA](../docs/figures/wiring.svg)

直连示例仅适用于 VIN 和总线端均兼容 3.3 V 的转接板。[接线条件](../README.md#模块接线) · [专用 XDC](../examples/pynq-z1/i2c.xdc)

![Vivado BD 中的 AXI 互连和时钟复位](../docs/figures/vivado.svg)

![寄存器、状态机、时钟使能和双向引脚](../docs/figures/core.svg)

硬件框图依据 [AXI 封装](../hdl) 和 [RTL](../src) 绘制，省略了互连的部分时钟复位引脚。实际工程按[端口表](../README.md#配置与连接自定义-ip)核对。

## 从总线到字节

![单主多从拓扑与上拉](../docs/figures/bus.svg)

![起始、停止、数据有效窗口和应答](../docs/figures/protocol.svg)

上图按 [NXP UM10204 §3.1](https://www.nxp.com/docs/en/user-guide/UM10204.pdf) 绘制，只表示电平关系。下方是 [testbench](../tests/i2c_tb.sv) 产生的数字仿真波形，时间轴取自实际仿真边沿。

![写操作，向寄存器 00 写入 01](../docs/timing/write.svg)

![读操作，从寄存器 C0 读回 EE](../docs/timing/read.svg)

![传感器结果块的 12 字节连续读，从末两个字节提取距离](../docs/timing/burst.svg)

![SDA 在第三个时钟释放，紧接 STOP](../docs/timing/clear.svg)

连续访问和总线清除由 [burst_tb](../tests/burst_tb.sv) 产生，两张图与上面的读写图都由 [timing.py](../tests/timing.py) 自动核对。

![读写路径与故障分支](../docs/figures/transactions.svg)

## 从调试信号到串口

![默认 125 MHz RTL 仿真中第二笔事务的末段](../docs/figures/capture.svg)

运行 `python3 tests/run.py --vcd` 后，打开 `build/i2c.vcd`，将 `state`、`status`、`data_rd` 设为十六进制，查看约 596–726 µs。图中是默认参数下的仿真记录。[板上 ILA 探针和采样深度](../README.md#上板排查)另有说明。

![串口预期输出，距离仅为示例](../docs/figures/serial.svg)

![PC 本地监视器的模拟双传感器数据](../docs/figures/monitor.png)

[运行监视器](../README.md#实时曲线与导出)可查看演示数据，或经 USB 串口采集开发板输出。示例图片使用模拟数据。

## 传感器与校准

![光学链路和数据通路](../docs/figures/sensor.svg)

![自动初始化和参考校准](../docs/figures/boot.svg)

![ST 的四种参考配置](../docs/figures/profiles.svg)

光学链路依据 [ST DS11555 图 1](https://www.st.com/resource/en/datasheet/vl53l0x.pdf#page=3)。白靶数据来自 [UM2039 表 6](https://www.st.com/resource/en/user_manual/um2039-world-smallest-timeofflight-ranging-and-gesture-detection-sensor-application-programming-interface-stmicroelectronics.pdf#page=22)，用来比较参考配置。本工程的测量参数与实现见 [configure_ranging](../examples/vl53l0x/vl53l0x.c)。

## 早期实验记录

![两次调试器实验的十六进制数据与早期测距脚本输出的前 25 个连续可见值](../docs/figures/history.svg)

数据从旧版的两张调试器截图和一张测距脚本截图转录。调试器用作模拟从机，接收和发送来自两次测试，`0x55` 是人为设定的返回值。脚本原记录缺少单位和参考距离，不能用于评估新版驱动的精度。[原始实验资料](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/bed6d3b403975bcd13c5bf7b7192d8456251ad5e/图片)保留在 `bed6d3b` 版本。
