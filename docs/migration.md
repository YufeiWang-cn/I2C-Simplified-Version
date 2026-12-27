# 工程迁移

## 从 v2.0.11 升级到 v2.0.12

[IP 封装](../hardware/ip/i2c_wyf/component.xml)的 `coreRevision` 为 8，接口仍为 `xilinx.com:user:i2c_wyf:2.0`。硬件配置相同时可复用比特流、XSA 和 BSP。

1. 先导出 CSV，另存每颗模块的校准参数。更新 [ST 核心](../third_party/vl53l0x/core)和[测距应用](../software/apps/ranging)，合并本机配置，清理并重编库与 ELF。复位传感器后再运行。
2. 替换整个 [tools/monitor](../tools/monitor) 并刷新，确认页眉显示 `v2.0.12`。自定义串口工具应按换行拼接数据，丢弃以 `!WYF_RANGE` 或 `!WYF_CAL` 结尾的整行，保留此前完整记录。标记后可能直接收到故障行。采样行、参数行和 CSV 列保持不变。[重启示例](figures/uart-reset.svg)
3. 改变激光脉冲周期时优先调用 `VL53L0X_SetVcselPulsePeriod`。关闭预测距后仍可能有步骤使用其时钟。若直接写过时序寄存器，请先[核对周期与预算](calibration.md#自定义测距时序与信号限值)再测距。

以下小节保留历史升级步骤。各节所列修订号对应当时的版本。跨版本升级请同时检查中间版本涉及的 RTL、驱动与目录变化。

## 从 v2.0.10 升级到 v2.0.11

[IP 封装](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/89ca29ccd558e45b80ad46f6cd67bdb41ff5753b/hardware/ip/i2c_wyf/component.xml)的 `coreRevision` 为 8，接口仍为 `xilinx.com:user:i2c_wyf:2.0`。RTL 和 BSP 驱动未变。硬件配置相同的工程可复用原比特流、XSA 和 BSP。

1. 先导出 CSV，另存每颗模块的 `WYF_PROFILE` 或 `WYF_SECOND_PROFILE`，记录原有基地址和滤波设置。若曾在应用外手动变更参考 SPAD，请核实保存的映射，必要时重新校准。
2. 同步替换 [ST 核心](../third_party/vl53l0x/core)、[测距库](../software/lib/vl53l0x)和[应用](../software/apps/ranging)。`vl53l0x_def.h` 增加了测量状态字段。合并本机配置，清理并重新编译所有依赖该头文件的对象、库和 ELF。给传感器复位后再运行。
3. 替换整个 [tools/monitor](../tools/monitor) 后刷新，确认页眉显示 `v2.0.11`。自定义串口工具应识别[校准启动标记](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/89ca29ccd558e45b80ad46f6cd67bdb41ff5753b/docs/figures/uart-reset.svg)并丢弃以 `!WYF_CAL` 结尾的整行。仅升级网页无法还原 v2.0.10 已用换行结束的残缺数字。采样行、参数行和 CSV 列保持不变。
4. 直接调用 ST API 时，先读完所需的连续末帧并清中断，再改增益、时序或执行校准。校准结束后启动新测量并等待就绪。参考 SPAD 数量或类型变化后，按[校准指南](calibration.md#校准异常与测距恢复)重新标定。

## 从 v2.0.9 升级到 v2.0.10

[IP 封装](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/844c3bf7f76f67ec76f80739c1ad55434c90506d/hardware/ip/i2c_wyf/component.xml)的 `coreRevision` 为 8，接口仍为 `xilinx.com:user:i2c_wyf:2.0`。硬件配置相同的工程可以沿用比特流、XSA 和 BSP。使用本版软件时请一并更新 ST 头文件和源文件，再清理并重编库与 ELF。

1. 备份每颗模块的校准参数、基地址和滤波设置。导出 CSV，另存 `WYF_PROFILE` 和 `WYF_SECOND_PROFILE`。
2. 替换 [ST 核心](../third_party/vl53l0x/core)和[测距应用](../software/apps/ranging)，合并本机配置。在 Vitis 中确认 `board_config.h` 和 `board_value.h` 均已导入。复位传感器后再运行。
3. 手动使用 ST API 时，检查 [Stop、清中断和 SPAD 写回](calibration.md#校准异常与测距恢复)的返回值。停机后如需保留连续末帧，请在清中断或重新启动之前读出。若曾直接改写序列，建议[显式启用最终步](figures/final-restore.svg)。
4. 替换整个 [tools/monitor](../tools/monitor) 后刷新，确认页眉显示 `v2.0.10`。校准程序在启动时新增一个换行。自定义串口工具应忽略空行。参数行、测距行与 CSV 列不变。遇到[无效参数](figures/monitor-invalid.png)时，参数栏仍显示上一份有效结果。

## 从 v2.0.8 升级到 v2.0.9

[IP 封装](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/a05336e9f8bc8d147be2e9aa562940e7c2bca7ff/hardware/ip/i2c_wyf/component.xml)的 `coreRevision` 为 8，接口仍为 `xilinx.com:user:i2c_wyf:2.0`。硬件配置相同时可以继续使用 v2.0.8 的比特流、XSA 和 BSP，无需重新打包 IP。

1. 备份每颗模块的 `WYF_PROFILE`、`WYF_SECOND_PROFILE` 和本机配置。导出 CSV，另存校准参数。
2. 更新 [ST 核心](../third_party/vl53l0x/core)、[测距库](../software/lib/vl53l0x)和[应用](../software/apps/ranging)。在 Vitis 中将新增的 [board_value.h](../software/apps/ranging/board_value.h) 与 [board_config.h](../software/apps/ranging/board_config.h) 放在同一目录，合并基地址、模式、标靶和滤波设置。清理并重编库与 ELF，复位传感器再运行。
3. 数值宏需要能由预处理器计算。优先使用显式 32 位掩码，例如 `UINT32_MAX >> 30`。GCC 下保留简单全一掩码用法，如 32 位 unsigned int 的 `~0U >> 30` 可得到 3。其他编译器、组合位运算或用该值作为条件时，请直接写 `UINT32_MAX`，例如 `(UINT32_MAX >> 30) & 5U`。乘法前先加宽，例如 `(5000000ULL*1000U)/5000000U`。若窄位回绕与宽位值不一致，编译会报告 `out_of_range_wide`。检查不能保证发现所有中间溢出。
4. 直接使用 ST 接口时，[单次测量等待读回](calibration.md#校准异常与测距恢复)期间，修改周期、启动校准或重复发起单次测量会返回 −30。参考 SPAD 管理失败后须复位并重新初始化。停用 Sigma 时查询值为 0。
5. 替换整个 [tools/monitor](../tools/monitor)，确认页眉显示 `v2.0.9`。出现[标靶冲突提示](figures/monitor-conflict.png)时，参数栏保留的是上一次结果，当前标靶应重新校准。串口格式与 CSV 列不变。

## 从 v2.0.7 升级到 v2.0.8

[IP 封装](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/179dd9a0a32f372ac367a597a24e232844957aff/hardware/ip/i2c_wyf/component.xml)的 `coreRevision` 为 8，接口仍为 `xilinx.com:user:i2c_wyf:2.0`。硬件配置相同时，可沿用 v2.0.7 的比特流、XSA 和 BSP。版本寄存器仍返回 `0x00020000`。

| 已有工程 | 需要更新的内容 |
| --- | --- |
| 测距与校准 | 备份 `WYF_PROFILE` 与 `WYF_SECOND_PROFILE`。更新 [ST 核心](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/179dd9a0a32f372ac367a597a24e232844957aff/third_party/vl53l0x/core)、[测距库](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/179dd9a0a32f372ac367a597a24e232844957aff/software/lib/vl53l0x)和[应用](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/179dd9a0a32f372ac367a597a24e232844957aff/software/apps/ranging)，合并本机配置，清理并重编库与 ELF。复位传感器再运行 |
| 自定义编译参数 | [数值宏](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/179dd9a0a32f372ac367a597a24e232844957aff/software/apps/ranging/board_config.h)需使用预处理器能识别的整数表达式。将强制类型转换、`sizeof` 和自定义枚举换成等效的整数常量。五种项目滤波枚举可继续使用。乘法前用 `ULL` 加宽大数 |
| 直接调用 ST API | 关闭 `FINAL_RANGE` 后查询该步超时返回 −4，普通测距返回 `VL53L0X_ERROR_INVALID_COMMAND`。相位校准失败也会暂停普通测距，见[异常恢复](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/179dd9a0a32f372ac367a597a24e232844957aff/docs/calibration.md#校准异常与测距恢复)。使用 `RANGE_IGNORE_THRESHOLD` 时，当前值改为每个 SPAD 的信号，调用方无需再除以 SPAD 数 |
| JTAG 自检 | 刷新 IP 目录并重新加载[脚本](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/179dd9a0a32f372ac367a597a24e232844957aff/hardware/ip/i2c_wyf/example_designs/debug_hw_design/i2c_wyf_v2_0_hw_test.tcl)。独占并复位主机后再运行。自检增加了第 8 个图案，异常时请先排障，再装载可信 TX 数据 |
| PC 监视器 | 导出 CSV 并另存校准参数。整体替换 [tools/monitor](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/179dd9a0a32f372ac367a597a24e232844957aff/tools/monitor)，确认页眉显示 `v2.0.8`。查看[参数保留位置](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/179dd9a0a32f372ac367a597a24e232844957aff/docs/figures/monitor-profile.png)，CSV 列定义不变 |

## 从 v2.0.6 升级到 v2.0.7

[IP 封装](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/83c712cf0ff7fea186af8c902239f4b46d08a041/hardware/ip/i2c_wyf/component.xml)的 `coreRevision` 为 7。接口仍为 `xilinx.com:user:i2c_wyf:2.0`。RTL、寄存器、BSP 和校准参数格式未改，硬件配置相同时可以继续使用 v2.0.6 的比特流和 XSA。`VERSION` 仍为 `0x00020000`。

| 已有工程 | 需要更新的内容 |
| --- | --- |
| 测距与校准 | 先保存两路校准参数。替换 [ST 核心](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/83c712cf0ff7fea186af8c902239f4b46d08a041/third_party/vl53l0x/core)和[测距入口](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/83c712cf0ff7fea186af8c902239f4b46d08a041/software/apps/ranging/main.c)，将本机配置合入新版 [board_config.h](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/83c712cf0ff7fea186af8c902239f4b46d08a041/software/apps/ranging/board_config.h)。`WYF_MODE` 直接使用工作模式宏。清理并重编库与 ELF，复位传感器再运行 |
| 直接调用 ST API | [检查自定义时序和信号阈值](calibration.md#自定义测距时序与信号限值)。直接设定最终步会改变总预算。批量设置的 MSRC 与预测距阈值必须能写成同一个寄存器值。启用中的最终信号阈值必须非零 |
| JTAG 自检 | 刷新 IP 目录并重新加载[脚本](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/83c712cf0ff7fea186af8c902239f4b46d08a041/hardware/ip/i2c_wyf/example_designs/debug_hw_design/i2c_wyf_v2_0_hw_test.tcl)。独占主机，先复位再运行自检。清理失败时请按名称核对对象，脚本不会再次删除同名事务 |
| PC 监视器 | 导出已有数据后整体替换 [tools/monitor](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/83c712cf0ff7fea186af8c902239f4b46d08a041/tools/monitor)，刷新并确认页眉显示 `v2.0.7`。切换校准程序时可[查看当前阶段](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/83c712cf0ff7fea186af8c902239f4b46d08a041/docs/figures/monitor-calibration.png)，校准参数请从日志另存 |

## 从 v2.0.5 升级到 v2.0.6

[IP 封装](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/c1640689bb3105e9d1a52898d427b7c86a8ee348/hardware/ip/i2c_wyf/component.xml)的 `coreRevision` 为 6。接口仍为 `xilinx.com:user:i2c_wyf:2.0`。硬件配置未变时，沿用 v2.0.5 的比特流、XSA 和 BSP 即可。`VERSION` 仍为 `0x00020000`。

| 已有工程 | 需要更新的内容 |
| --- | --- |
| 测距与校准 | 备份 `WYF_PROFILE` 和 `WYF_SECOND_PROFILE`。更新 [ST 核心](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/c1640689bb3105e9d1a52898d427b7c86a8ee348/third_party/vl53l0x/core)的头文件和源文件，替换 [main.c](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/c1640689bb3105e9d1a52898d427b7c86a8ee348/software/apps/ranging/main.c)，将板级参数合入新版 [board_config.h](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/c1640689bb3105e9d1a52898d427b7c86a8ee348/software/apps/ranging/board_config.h)。清理并重编库与 ELF，复位传感器再运行 |
| 直接调用 ST API | 先查看[测量预算与参数恢复](calibration.md#测量预算与参数恢复)。过短的最终测距时长、周期溢出等配置会返回 `VL53L0X_ERROR_INVALID_PARAMS`。同一读数在 Sigma 阈值附近可能改变有效性，请用实际标靶复测 |
| JTAG 自检 | 刷新 IP 目录并重新加载[脚本](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/c1640689bb3105e9d1a52898d427b7c86a8ee348/hardware/ip/i2c_wyf/example_designs/debug_hw_design/i2c_wyf_v2_0_hw_test.tcl)。若自检失败，按下文检查事务对象并重新装载 TX 数据 |
| PC 监视器 | 导出已有记录，替换整个 [tools/monitor](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/c1640689bb3105e9d1a52898d427b7c86a8ee348/tools/monitor) 并刷新。确认页眉显示 `v2.0.6`。保留串口连接切换单双路时，确保收到完整的启动信息和采样表头。参见[双路故障示例](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/c1640689bb3105e9d1a52898d427b7c86a8ee348/docs/figures/monitor-mixed.png) |

## 从 v2.0.4 升级到 v2.0.5

[IP 封装](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/db7d0b3359b3319b40a0866f90d4db5611901830/hardware/ip/i2c_wyf/component.xml)的 `coreRevision` 为 5。接口仍为 `xilinx.com:user:i2c_wyf:2.0`。RTL、地址映射、驱动接口、`WYF_PROFILE`、串口格式和 CSV 列均未改变。硬件配置相同时可以继续使用 v2.0.4 的比特流与 XSA。

| 已有工程 | 需要更新的内容 |
| --- | --- |
| 测距与校准 | 替换 [ST 核心](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/db7d0b3359b3319b40a0866f90d4db5611901830/third_party/vl53l0x/core)，保留本机配置，清理并重编库与应用。若曾将单项读回值写回配置，低 3 位无法从寄存器反推，请优先使用原始校准记录 |
| 直接调用 ST API | v2.0.5 在默认序列下可成对使用 `VL53L0X_GetDeviceParameters` 和 `VL53L0X_SetDeviceParameters`。关闭最终测距、更改底层超时或修改限值开关的项目请先升级到 v2.0.6。查看芯片实际采用的串扰率时，使用[单项查询](calibration.md#非默认线性增益下的串扰补偿)。定时连续模式下，振荡校准值为 0 时按原始毫秒数读取测量周期 |
| BSP 自检 | 刷新 Vivado 的 IP 目录，确认 Vitis 使用[新版驱动](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/db7d0b3359b3319b40a0866f90d4db5611901830/hardware/ip/i2c_wyf/drivers/i2c_wyf_v2_0/src)。重新生成并编译 BSP，清理并重建应用。手动导入时同步替换 `i2c_wyf_selftest.c` |
| JTAG 自检 | 重新加载[调试脚本](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/db7d0b3359b3319b40a0866f90d4db5611901830/hardware/ip/i2c_wyf/example_designs/debug_hw_design/i2c_wyf_v2_0_hw_test.tcl)。若操作和清理都失败，检查两条错误信息，按提示核实本次创建的事务是否残留 |
| PC 监视器 | 导出已有记录，替换整个 [tools/monitor](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/db7d0b3359b3319b40a0866f90d4db5611901830/tools/monitor) 并刷新。确认页眉显示 `v2.0.5`。若看到[启动失败](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/db7d0b3359b3319b40a0866f90d4db5611901830/docs/figures/monitor-startup.png)，修正配置后重新编译、下载程序 |

## 从 v2.0.3 升级到 v2.0.4

**原硬件可以沿用。** [IP 封装](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/2dff87f67dd6fa6b84fa15db2fc4b285cc27907f/hardware/ip/i2c_wyf/component.xml)的 `coreRevision` 为 4。IP 接口仍为 `xilinx.com:user:i2c_wyf:2.0`。RTL、地址映射、驱动接口、`WYF_PROFILE` 和串口格式均未改变。硬件配置相同的 v2.0.3 工程可以沿用比特流与 XSA。

| 已有工程 | 需要更新的内容 |
| --- | --- |
| 测距或校准 | 替换 [ST 核心](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/2dff87f67dd6fa6b84fa15db2fc4b285cc27907f/third_party/vl53l0x/core)，保留本机配置，清理并重编库与应用。若曾使用表达式定义校准阈值，请核对阈值和此前的标定结果。保存的参数不会自动重算 |
| BSP 自检 | 在 Vivado 刷新 IP 目录。确认 Vitis 使用[新版驱动源码](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/2dff87f67dd6fa6b84fa15db2fc4b285cc27907f/hardware/ip/i2c_wyf/drivers/i2c_wyf_v2_0/src)，重新生成并编译 BSP，再清理并重建应用。若手动导入驱动，请同步替换自检文件，避免工程仍链接旧副本 |
| JTAG 自检 | 在独占 AXI 主机且控制器空闲时，重新加载[新版 Tcl 脚本](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/2dff87f67dd6fa6b84fa15db2fc4b285cc27907f/hardware/ip/i2c_wyf/example_designs/debug_hw_design/i2c_wyf_v2_0_hw_test.tcl)。恢复后会读回 TX0，失败时先检查报错和寄存器内容 |
| PC 监视器 | 先导出记录，替换整个 [tools/monitor](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/2dff87f67dd6fa6b84fa15db2fc4b285cc27907f/tools/monitor) 并刷新。页眉应显示 `v2.0.4`。两路设备消息都可在下方展开查看 |

## 从 v2.0.2 升级到 v2.0.3

**接口兼容性**　IP 仍为 `xilinx.com:user:i2c_wyf:2.0`，封装的 `coreRevision` 为 3。AXI 寄存器、驱动接口、`WYF_PROFILE` 和串口格式不变。`VERSION=0x00020000` 只能区分接口版本。

1. **独立 RTL**　替换 [RTL 源文件](../hardware/ip/i2c_wyf/rtl)，重新综合、实现并生成比特流。以前可能跨过 `0xFF` 的访问现在立即返回 `0x12`。确认上层请求满足 [8 位寄存器边界](../README.md#硬件结构)，按目标器件的寄存器规则拆分访问。
2. **Vivado IP**　刷新 IP Catalog，检查 [v2.0.3 的 component.xml](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/ca4969647cf2d8eef32e4eef4de7d4d66fd720be/hardware/ip/i2c_wyf/component.xml) 的封装修订号。重新生成 IP 输出、比特流和 XSA，在 Vitis 更新硬件描述。AXI 封装原本就有跨界保护。若只更新固件和监视器，原 v2.0.2 硬件可继续使用，但其中的独立核心不含本次 RTL 修改。
3. **Vitis**　同时更新[应用](../software/apps/ranging)、[传感器库](../software/lib/vl53l0x)及 [ST 核心](../third_party/vl53l0x)。保留本机的配置和逐颗校准参数，清理并重编整个应用。已有灰靶系数不会自动重算。要采用新算法，请在原装配条件下按[灰靶步骤](calibration.md#3-最终盖板的串扰校准)重新标定，并保存新参数。
4. **浏览器**　先导出记录，替换整个 [v2.0.3 监视器](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/ca4969647cf2d8eef32e4eef4de7d4d66fd720be/tools/monitor) 后刷新页面。页眉应显示 `v2.0.3`。暂停时状态提示保持实时更新，距离和曲线在恢复显示后刷新。

## 从 v2.0.1 升级到 v2.0.2

1. **Vitis**　更新[传感器库](../software/lib/vl53l0x)和 [ST 核心](../third_party/vl53l0x)，保留本机的基地址和逐颗校准参数。`VL53L0X_Context` 增加了连续无效计数，清理并重编库和应用。原有 `WYF_PROFILE` 格式不变。若要重新计算偏移，请按[白靶校准步骤](calibration.md#2-白靶偏移校准)操作，装有盖板时再校准串扰。
2. **串口监视器**　先导出已有记录，再替换整个 [tools/monitor](../tools/monitor) 并刷新页面。纯采样 CSV 仍为五列。含设备事件时追加 `event,stage,rc,st,recovered`。导入程序应按表头读取，统计采样时跳过序号为空的事件行。[查看字段说明](../README.md#实时曲线与导出)
3. **Vivado**　RTL、IP 封装和寄存器映射未变。硬件配置相同时可以沿用 v2.0.1 的比特流和 XSA。使用新版脚本重新构建时，请核对时钟、覆盖率、时序和 DRC 报告，详见[验证报告](verification.md#实板验收清单)。

从 v2.0 直接升级时，请先完成下方的硬件更新，再按照上述步骤重编应用。

## 从 v2.0 升级到 v2.0.1

先看仓库根目录。若已有 `hardware/` 和 `software/`，你使用的是[重构版 v2.0](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/482a9c60a59f405a7d1bf1cb0b9f216054ca83fc) 的布局，直接更新以下三项即可。

1. **Vivado**　刷新 [v2.0.1 的 IP 目录](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/f80e5de8ce30739043b126f1e75c82c6133d43f4/hardware/ip/i2c_wyf)，检查 [同版 component.xml](https://github.com/YufeiWang-cn/I2C-Simplified-Version/blob/f80e5de8ce30739043b126f1e75c82c6133d43f4/hardware/ip/i2c_wyf/component.xml) 的 `coreRevision` 为 `2`，核对工程引用的源文件，重新生成输出产品、比特流和 XSA。IP 仍为 `xilinx.com:user:i2c_wyf:2.0`，`VERSION=0x00020000` 只能确认接口兼容，不能判断是否含本次总线清除修复。
2. **Vitis**　更新平台硬件描述，清理并重建 BSP 和应用。同步替换[项目库](../software/lib/vl53l0x)和 [ST 核心](../third_party/vl53l0x)，把本机的基地址、滤波和校准定义合并到新版 [board_config.h](../software/apps/ranging/board_config.h)。重新配置 FPGA 并下载新 ELF。
3. **串口监视器**　先导出需要的 CSV，更新整个 [tools/monitor](../tools/monitor) 并刷新页面。串口格式不变。

### 使用 IP 自带示例时

- [AXI 仿真](../hardware/ip/i2c_wyf/example_designs/bfm_design/design.tcl) 在独立仿真文件集中运行自带的 100 MHz 激励。无需额外的厂商 BFM 或生成的地址头文件。
- [JTAG 调试工程](../hardware/ip/i2c_wyf/example_designs/debug_hw_design/design.tcl) 单独使用 JTAG-to-AXI Master。先核对时钟、复位和约束，再生成并下载这个工程的比特流。独占该主机时，按 [AMD 调试说明](https://docs.amd.com/r/2022.2-English/ug835-vivado-tcl-commands/report_hw_axi_txn) 初始化主机。例如在 Hardware Manager 中先执行 `reset_hw_axi [get_hw_axis hw_axi_1]`，实际主机名以工程为准。加载[自检脚本](../hardware/ip/i2c_wyf/example_designs/debug_hw_design/i2c_wyf_v2_0_hw_test.tcl)只定义函数，按建工程脚本输出的实际基地址和主机名执行 `i2c_wyf_hw_test`。自检读取版本，再连续读取 TX0 两次。两次结果不一致时退出，不写 TX0。若一致，先试写一对互补图案，再用 5 组掩码区分 32 个位的位置，最后写全零图案检查反相跟随。如果原值为零，最后一组改用全一。每次都检查读回，最后尝试恢复并核对原值。请勿与其他访问同一 IP 的程序并行运行。
- **自检失败时**　持续读错同一位会让原始快照也出错。排除读写故障后，在下一笔传输前从可信数据重新装载 TX0。脚本只清理能确认属于本次创建的事务。创建、查询或删除失败时，请根据报错中的名称在 Hardware Manager 中核对归属。删除异常可能发生在原对象已经移除之后，脚本不会按名字重删。自检期间应独占主机，避免外部程序同时替换对象。
- 以上两项均为独立的寄存器示例。按[测距上板流程](../README.md#接入开发板)搭建的 PS 工程无需执行这些脚本。

## 从重构前的目录迁移

仅当根目录还存在 `examples/` 和 `component.xml` 时，才需要下表。[最初的 v2.0 源码（6403e2d）](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/6403e2daed8b03fa02626516d5ca14ce0f607a9a) 固定指向重构前的提交。当前 `v2.0` 标签对应重构版 `482a9c6`。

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

把旧工程中复制的 `vl53l0x.c` 和 `vl53l0x_platform.c` 替换为同一版本的下列文件。使用本次发布的 [ST 依赖](../third_party/vl53l0x) 的 5 个核心源文件。完整导入步骤见[创建裸机应用](../README.md#创建裸机应用)。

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
| `main.c` | [单次测距](../software/apps/ranging) | 测量就绪后一次读回状态和距离，高字节左移 8 位后与低字节合并。只发布状态有效的样本 |
| `*_tb.v` | [总线与 AXI 自检](../tests) | 从机在第 9 拍应答，替代永久下拉和手工延时，覆盖异常与恢复 |

升级时重新生成 IP、比特流和 BSP。v2.0 保留单字节寄存器偏移。最初的硬件没有 `0x14` 完成状态，后来的 1.0 版本有状态但没有 v2.0 的长度、版本和中断寄存器。请从工程中移除旧驱动和 1.0 封装，再引入 [v2.0 驱动](../hardware/ip/i2c_wyf/drivers/i2c_wyf_v2_0/src) 和 [IP 清单](../hardware/ip/i2c_wyf/component.xml)。软件检查 `0x2C` 是否读回 `0x00020000`。SCL 必须支持双向回读，复用 ILA 时请在当前工程中重新选取探针。

[返回项目说明](../README.md)
