# 工程图集

[返回项目首页](../README.md) · [完整上板流程](../README.md#接入开发板) · [标靶校准](calibration.md)

按接线、时序和调试顺序阅读。除监视器截图外，所有图均为可缩放的 SVG，点击可单独查看。蓝色和绿色分别表示时序图里的 SCL 和 SDA，紫色标记每个字节后的应答位。

## 从板卡接到传感器

![PYNQ-Z1 的 Arduino 数字口 D8 接 SCL，D9 接 SDA](figures/wiring.svg)

直连示例仅适用于 VIN 和总线端均兼容 3.3 V 的转接板。[接线条件](../README.md#模块接线) · [专用 XDC](../hardware/boards/pynq-z1/i2c.xdc)

![Vivado BD 中的 AXI 互连和时钟复位](figures/vivado.svg)

![主机检查地址范围并回传结果与状态。完成事件尚未确认且中断已使能时，AXI 层拉高 irq](figures/core.svg)

硬件框图依据 [AXI 封装](../hardware/ip/i2c_wyf/rtl/axi) 和 [独立 RTL](../hardware/ip/i2c_wyf/rtl) 绘制，省略了互连的部分时钟复位引脚。实际工程按[端口表](../README.md#配置与连接自定义-ip)核对。 图中 `1C` 和 `20` 分别表示中断使能与挂起寄存器的十六进制偏移。独立主机只回传结果与状态，`irq` 在 AXI 层生成。

## 从总线到字节

![单主多从拓扑与上拉](figures/bus.svg)

![起始、停止、数据有效窗口和应答](figures/protocol.svg)

上图按 [NXP UM10204 §3.1](https://www.nxp.com/docs/en/user-guide/UM10204.pdf) 绘制，只表示电平关系。下方是 [testbench](../tests/hardware/i2c_tb.sv) 产生的数字仿真波形，时间轴取自实际仿真边沿。

![写操作，向寄存器 00 写入 01](timing/write.svg)

![读操作，从寄存器 C0 读回 EE](timing/read.svg)

![传感器结果块的 12 字节连续读，从末两个字节提取距离](timing/burst.svg)

![读取 0x40 中途复位，SDA 先高后低，9 拍恢复时钟后独立发出 STOP](timing/clear.svg)

最后一图中，第 1 拍的高电平来自尚未发完的数据，不能据此提前结束总线清除。连续访问和总线清除由 [burst_tb](../tests/hardware/burst_tb.sv) 产生，两张图与上面的读写图都由 [timing.py](../tests/hardware/timing.py) 自动核对。

![读写路径与故障分支](figures/transactions.svg)

## 从调试信号到串口

![默认 125 MHz RTL 仿真中第二笔事务的末段](figures/capture.svg)

运行 `python3 tests/run.py --vcd` 后，打开 `build/i2c.vcd`，将 `state`、`status`、`data_rd` 设为十六进制，查看约 596–726 µs。图中是默认参数下的仿真记录。[板上 ILA 探针和采样深度](../README.md#上板排查)另有说明。

![串口预期输出，从启动标记到首条有效测量](figures/serial.svg)

![双路切回单路，串口残行之后仍能识别首条就绪或故障消息](figures/uart-reset.svg)

[固件](../software/apps/ranging/main.c)在初始化前发送启动标记。普通测距使用 `!WYF_RANGE`，校准使用 `!WYF_CAL`。两种标记都隔开复位打断的半行。参见[协议回归](../tests/monitor/protocol.test.js)和[浏览器导出测试](../tests/monitor/browser.test.cjs)。

![PC 本地监视器的模拟双传感器数据](figures/monitor.png)

[运行监视器](../README.md#实时曲线与导出)可查看演示数据，或经 USB 串口采集开发板输出。示例图片使用模拟数据。

![模拟串口中出现四次无效采样，随后通道 0 报 NACK，距离清空，保留历史曲线和错误原因](figures/monitor-fault.png)

**怎样区分无效样本和设备故障？** 上图用模拟串口输入两组无效样本，每组两次，曲线留下两处空隙。随后通道 0 在单次测距时收到 NACK。串口仍连接，通道 1 继续采样，通道 0 的两个距离栏显示为横线，错误原因保留在图下方。

![模拟故障恢复后，暂停的曲线和计数保持原样，图下方显示传感器正在采样](figures/monitor-paused.png)

**怎样判断暂停期间是否恢复？** 在上一幅图的故障发生后暂停显示，模拟 0 路重新初始化并送入 418 mm 的有效样本。提示已更新为“正在采样”，故障前的 108 个有效样本和 4 个无效样本仍显示在计数栏中。点击“继续显示”后，距离刷新为 418 mm，有效计数增至 109。

![0 路尚未收到数据，图下提示等待，展开日志后可查看 1 路先前的故障](figures/monitor-empty.png)

**怎样区分当前状态与历史消息？** 手动选中没有数据的 0 路，模拟 1 路先报故障，再送入 352 mm 的读数。图下提示等待 0 路，计数仍为零。下方日志保留 1 路曾经发出的故障消息。手动切换到 1 路即可查看新读数，切换也会解除暂停。

![模拟双路基地址重复，默认选中 0 路、日志折叠，页面提示测距程序已停止](figures/monitor-startup.png)

**串口已连接，为什么没有第一帧？** 此处固件只报告了 1 路与 0 路的 AXI 基地址重复，随即退出。顶部提示会同时出现在两个通道。请核对 `WYF_SECOND_BASEADDR`、Address Editor 和 `xparameters.h`，修正后重新编译并运行。滤波配置非法也会导致程序退出。

![通道 1 滤波配置非法导致停机，图下仍显示通道 0 在读取型号 ID 时遇到 NACK](figures/monitor-mixed.png)

**同一轮启动出现两个故障。** 顶部提示定位到 1 路滤波配置。图下的 `model ID`、`rc=-3` 和 `ST=-20` 属于 0 路。修正中值窗口后，还要检查 0 路接线和器件应答。两条原始事件均可导出。

![通道 1 由采样切换到 100 mm 白靶校准，旧距离消失，历史曲线保留](figures/monitor-calibration.png)

**怎样判断曲线是不是实时的？** 看到白靶或灰靶校准提示时，图中的曲线和 120 个有效样本属于上一段测距。监视器清空两路距离栏，收到新样本后再更新。即使提示丢失，收到专属标靶校准失败消息也会结束两路旧采样。

![校准完成后展开设备消息，可见单独保留的有效参数行](figures/monitor-profile.png)

![灰靶提示后收到串扰率为零的参数，监视器显示冲突并保留上次有效值 1093](figures/monitor-conflict.png)

![灰靶串扰率为 7 时明确报告参数无效，最近一次有效值仍为 1093](figures/monitor-invalid.png)

截图使用模拟串口。灰靶串扰率的 Q16.16 原始值应在 8–524287 之间。收到 0 属于标靶冲突，收到 7 属于参数无效。两种情况下参数栏都保留上一次有效结果，请核对模块并重新校准。

**怎样保存结果？** [校准完成画面](figures/monitor-profile.png)中的 `#define WYF_PROFILE { 7, 0, 500, 0 }` 是模拟白靶偏移校准的输出。首行参数与下方最近 10 条消息分开保存。清空记录、再次校准或切换来源之前，请复制自己传感器的完整参数行。

## 传感器与校准

![关闭预测距再恢复最终步，同一组 151 个预算点的两种处理路径](figures/final-restore.svg)

橙色代表沿用旧时序时被拒绝的 29 组预算。显式启用最终步后，程序重新计算超时，151 组均能测距并恢复参数。参见[时序说明](calibration.md#测量预算与参数恢复)。

![光学链路和数据通路](figures/sensor.svg)

![初始化、异常参数检查和参考校准](figures/boot.svg)

![寄存器模型中，软件按剩余信号判断能否校正距离](figures/compensation.svg)

[软件串扰补偿](calibration.md#非默认线性增益下的串扰补偿)示例使用增益 999，两组读数各自使用不同的串扰率和有效 SPAD 数。默认应用使用增益 1000。

![从同一个 Q16.16 补偿率到芯片和软件分别使用的值](figures/xtalk-rate.svg)

同一份配置在两种增益下有不同的计算精度。芯片只能表示 8 的整数倍，因而丢掉余数 5。批量保存参数时，驱动会先核对寄存器，再决定是否保留这 3 位。

![相同超时编码下，快照保留请求预算，Sigma 按实际测距时长计算](figures/timing-budget.svg)

[测量预算与参数恢复](calibration.md#测量预算与参数恢复)解释了单项查询与批量快照的用途。色带表示解码后各部分时长占比，实际预算还包括图中列出的其他开销。

![比较两种激光脉冲周期配置，合法请求执行相位校准，非法请求不写设备](figures/vcsel.svg)

[自定义时序](calibration.md#自定义测距时序与信号限值)时，能否切换周期取决于新配置下的时钟数，即使测量总预算相同，结果也可能不同。图中两列为独立的模型输入。

![启用串扰补偿，复现 1078 mm 至 1079 mm 之间的脉宽计算边界](figures/sigma-xtalk.svg)

上图固定信号和环境光，改变距离。与[弱信号扫描](verification.md#阶段一--错误回归)中固定距离、递增环境光的测试条件不同。

![模型模拟相位校准错误，比较重试后的序列、预算与下一次采样](figures/phase-recovery.svg)

**重试成功后实际执行了什么？** 模型用 `0x02` 表示相位校准。恢复到 `0xE8` 后，第一次采样应启动普通测距。图中计数从重试成功时开始，不含重试本身执行的校准。实际操作请按[校准异常与测距恢复](calibration.md#校准异常与测距恢复)复位设备。

![ST 的四种参考配置](figures/profiles.svg)

光学链路依据 [ST DS11555 图 1](https://www.st.com/resource/en/datasheet/vl53l0x.pdf#page=3)。白靶数据来自 [UM2039 表 6](https://www.st.com/resource/en/user_manual/um2039-world-smallest-timeofflight-ranging-and-gesture-detection-sensor-application-programming-interface-stmicroelectronics.pdf#page=22)，用来比较参考配置。本工程的测量参数与实现见 [configure_ranging](../software/lib/vl53l0x/vl53l0x.c)。

## 早期实验记录

![两次调试器实验的十六进制数据与早期测距脚本输出的前 25 个连续可见值](figures/history.svg)

数据从旧版的两张调试器截图和一张测距脚本截图转录。调试器用作模拟从机，接收和发送来自两次测试，`0x55` 是人为设定的返回值。脚本原记录缺少单位和参考距离，不能用于评估新版驱动的精度。[原始实验资料](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/bed6d3b403975bcd13c5bf7b7192d8456251ad5e/图片)保留在 `bed6d3b` 版本。
