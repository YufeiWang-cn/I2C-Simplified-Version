# 工程迁移

## 从 v2.0 发布包切换到当前目录

[原始 v2.0 版本](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/v2.0) 保留发布时的布局。当前分支整理了目录并拆分模块，IP 仍是 `xilinx.com:user:i2c_wyf:2.0`。已部署的 v2.0 固件和硬件可以继续使用。

| 原路径 | 当前入口 | 迁移操作 |
| --- | --- | --- |
| `component.xml`、`bd/`、`xgui/`、`example_designs/` | [hardware/ip/i2c_wyf](../hardware/ip/i2c_wyf) | 在 Vivado 移除原 IP 搜索路径，添加新目录并刷新 IP Catalog，避免同时加载两个同版本 IP |
| `src/*.v`、`hdl/*.v` | [rtl](../hardware/ip/i2c_wyf/rtl) 和 [rtl/axi](../hardware/ip/i2c_wyf/rtl/axi) | 用手工文件清单时加入 [i2c_burst_top.v](../hardware/ip/i2c_wyf/rtl/i2c_burst_top.v)。需要兼容单字节入口时再编译 `top.v` |
| `src/*.xdc` | [constraints](../hardware/ip/i2c_wyf/constraints) | 这里是独立 RTL 使用的模板。PYNQ-Z1 请用板级约束 |
| `drivers/` | [IP 内的 BSP 驱动](../hardware/ip/i2c_wyf/drivers/i2c_wyf_v2_0/src) | 若手工编译驱动，更新头文件路径，避免与 BSP 重复链接 |
| `scripts/pynq_z1.tcl`、`examples/pynq-z1/` | [hardware/boards/pynq-z1](../hardware/boards/pynq-z1) | 改用 `create_project.tcl`，参数与之前一致。脚本会加载同目录中的 XDC |
| `examples/vl53l0x/` | [测距应用](../software/apps/ranging) 和 [传感器库](../software/lib/vl53l0x) | 保留本机 `board_config.h` 定义，把库目录加入头文件路径，使用下方的四个源文件 |
| `examples/irq/` | [software/apps/irq](../software/apps/irq) | 中断示例单独建应用，每个应用只保留一个 `main.c` |
| `tests/c/`、`tests/*.sv`、`tests/*.js` | [固件测试](../tests/firmware)、[硬件测试](../tests/hardware)、[监视器测试](../tests/monitor) | 从根目录执行 `python3 tests/run.py` 的方式不变，分项命令见[验证报告](verification.md) |
| `图片/`、`代码备份/` | [图集](gallery.md) 和本页 | 历史实验链接仍指向原始提交 |

### Vitis 源文件清单

把旧工程中复制的 `vl53l0x.c` 和 `vl53l0x_platform.c` 替换为同一版本的下列文件。保留 [ST 依赖](../third_party/vl53l0x) 的 5 个核心源文件。完整导入步骤见[创建裸机应用](../README.md#创建裸机应用)。

- [vl53l0x.c](../software/lib/vl53l0x/vl53l0x.c) 负责初始化、参考和标靶校准、单次测距。
- [vl53l0x_filter.c](../software/lib/vl53l0x/vl53l0x_filter.c) 维护每路滤波状态，只接收有效测量值。
- [vl53l0x_compat.c](../software/lib/vl53l0x/vl53l0x_compat.c) 实现原有单传感器调用接口。
- [vl53l0x_platform.c](../software/lib/vl53l0x/vl53l0x_platform.c) 将 ST 平台调用转换成 AXI I²C 驱动操作。

应用继续包含 [vl53l0x.h](../software/lib/vl53l0x/vl53l0x.h)。不要把 `tests/firmware/stubs` 加到板上工程的头文件搜索路径。

## 从早期工程迁移

旧目录中有同名 RTL 副本，递归加入 Vivado 会重复定义模块。当前版本将可编译代码集中在以下位置，早期源码可在 [早期版本 5587f17](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/5587f172b3295b11728adb0f74c95d6b3586671c/代码备份) 中查看。

| 原文件 | 当前入口 | 主要改动 |
| --- | --- | --- |
| `divider.v` | [半周期计时器](../hardware/ip/i2c_wyf/rtl/divider.v) | 原 8 位计数器无法计到 313。现按参数推导位宽，使用时钟使能 |
| `i2c_master.v`、`top.v` | [独立主机](../hardware/ip/i2c_wyf/rtl/top.v) | 修复写数据 ACK 后无法进入 STOP 的分支。SCL、SDA 都改为开漏，增加状态输出 |
| `i2c_wyf_v1.0.v`、`i2c_wyf_v1_0_S00_AXI.v` | [AXI 包装层](../hardware/ip/i2c_wyf/rtl/axi) | 写地址和数据分别握手，响应受阻时保留数据。新增只读 STATUS |
| `operation.h` | [i2c_wyf.h](../hardware/ip/i2c_wyf/drivers/i2c_wyf_v2_0/src/i2c_wyf.h) | 由固定延时改为有界轮询。读数据用指针返回，错误由函数返回值报告 |
| `main.c` | [单次测距](../software/apps/ranging) | 测量就绪且状态有效后再读取距离，高字节左移 8 位后与低字节合并 |
| `*_tb.v` | [总线与 AXI 自检](../tests) | 从机在第 9 拍应答，替代永久下拉和手工延时，覆盖异常与恢复 |

升级时重新生成 IP、比特流和 BSP。v2.0 保留单字节寄存器偏移。最初的硬件没有 `0x14` 完成状态，后来的 1.0 版本有状态但没有 v2.0 的长度、版本和中断寄存器。请从工程中移除旧驱动和 1.0 封装，再引入 [v2.0 驱动](../hardware/ip/i2c_wyf/drivers/i2c_wyf_v2_0/src) 和 [IP 清单](../hardware/ip/i2c_wyf/component.xml)。软件检查 `0x2C` 是否读回 `0x00020000`。SCL 必须支持双向回读，复用 ILA 时请在当前工程中重新选取探针。

[返回项目说明](../README.md)
