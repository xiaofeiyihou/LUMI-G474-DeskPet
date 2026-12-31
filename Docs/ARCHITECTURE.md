# 从固件到模拟器

[项目首页](../README.md) · [使用指南](GUIDE.md) · [测试与样本](TESTS.md)

LUMI 把界面、输入事件、测量算法和网络协议放在 [App](../App/) 中。硬件通过 [platform.h](../App/platform.h) 提供时钟、屏幕、串口和设置读写接口。这让桌面程序和实板可以调用同一套页面代码，也让主机测试能直接验证一次点击到底会发生什么。

## 构建

### Keil MDK

1. 安装支持 STM32G474VET6 的器件包和 Arm Compiler 6。工程文件按 **Arm Compiler 6.15、STM32G4xx_DFP 2.2.0** 配置。若本机仅装有其他 AC6 版本，先在目标设置里选好实际编译器。
2. 打开 [MDK-ARM/LUMI.uvprojx](../MDK-ARM/LUMI.uvprojx)，对目标 `LUMI` 执行 **Rebuild**。输出为 `MDK-ARM/LUMI/LUMI.hex` 和 `LUMI.axf`。
3. 下载前按所用调试器选择 ST-LINK 或 CMSIS-DAP、SWD 和 STM32G47x-8x 512 KiB Flash 算法。若需保留设置，选按扇区擦除，核对[分散加载文件](../MDK-ARM/LUMI.sct)。

### GNU Arm 与主机 GCC

从仓库根目录运行。构建脚本需要 Python 3.9 或更新版本。常规固件构建仅使用 Python 标准库和 Arm GNU Toolchain。主机测试需要本机 GCC，Windows 图形模拟器使用 MinGW-w64。

```powershell
python Tools/build.py verify
python Tools/build.py test
python Tools/build.py firmware
python Tools/build.py sim
python Tools/frames.py
```

| 命令 | 结果和注意事项 |
| --- | --- |
| `verify` | 核对现有 HEX 校验和、地址范围、向量与 BIN 内容。只做文件检查。 |
| `test` | 将 [test_core.c](../Tests/test_core.c) 和应用层编译成主机程序并运行，不需要连接硬件。 |
| `firmware` | 生成 `build/LUMI.elf`、`build/LUMI.map` 并更新 `Firmware/LUMI.bin` 和 `Firmware/LUMI.hex`。生成后自动执行校验。 |
| `sim` | 生成离屏画面到 `build/*.565`，Windows 下同时生成图形模拟器。其他系统只生成离屏程序。 |
| `all` | 顺序运行 `test`、`firmware` 和 `sim`。更新截图需额外执行 `python Tools/frames.py`。 |

默认从 PATH 查找 `arm-none-eabi-gcc`、`arm-none-eabi-objcopy`、`arm-none-eabi-size` 和 `gcc`。若工具不在 PATH，设置 `ARM_GCC` 为含目录、以 `arm-none-eabi-` 结尾的完整前缀，`HOST_CC` 为本机 GCC 可执行文件路径。

**构建会更新发布文件。** 比对仓库原始版本时先执行 `verify`，或在另一份工作副本重编。Keil 和 GCC 输出位置不同，切换工具链后要核对实际下载文件。

## 一次上电发生什么

1. [Board/main.c](../Board/main.c) 启动 HAL、系统时钟、串口、RTC、屏幕和输入。时钟优先使用 8 MHz HSE，启动失败时改用 HSI，PLL 配置目标为 170 MHz。
2. [App/desk.c](../App/desk.c) 初始化全局 `desk`，读取设置，确定页面尺寸和方向。随后探测 GY-87，先画首帧，再点亮背光。
3. 主循环轮询串口、触摸与按键、传感器、RTC，最后调用 `desk_tick()` 推进网络、姿态、时间、熄屏和界面。空闲时执行 `__WFI()` 等待中断。
4. [Board/uart.c](../Board/uart.c) 接收 ESP 的 AT 回复，并交给 [App/network.c](../App/network.c) 处理。USART1 用于诊断，USART3 用于 ESP。耗时网络操作分步骤推进。

| 想改动的部分 | 源码入口 |
| --- | --- |
| 伙伴外观、眼睛、爱心和表情 | [pet.c](../App/pet.c)、[home.c](../App/home.c)、[shell_asset.py](../Tools/shell_asset.py) |
| 页面、按钮命中和触摸映射 | [ui.c](../App/ui.c)、[desk.c](../App/desk.c)、[touch.c](../App/touch.c)、[input.c](../Board/input.c) |
| 罗盘、气泡、海拔和校准 | [instruments.c](../App/instruments.c)、[motion.c](../App/motion.c)、[gy87.c](../Board/gy87.c)、[barometer.h](../App/barometer.h) |
| 设备设置和网络面板 | [panels.c](../App/panels.c)、[portal.c](../App/portal.c)、[Web/index.html](../Web/index.html) |
| 日期、天气字段与联网流程 | [timebase.c](../App/timebase.c)、[protocol.c](../App/protocol.c)、[protocol.h](../App/protocol.h)、[network.c](../App/network.c) |
| 保存设置与 RTC | [profile.c](../App/profile.c)、[backup.c](../Board/backup.c) |
| 替换屏幕或做软件演示 | [panel.c](../Board/panel.c)、[gfx.c](../App/gfx.c)、[simulator.c](../Simulator/simulator.c) |

## 为什么只画 16 行

240 × 320 的 RGB565 全帧需要 153,600 字节，即 150 KiB。当前链接脚本给常规 RAM 分配 96 KiB。固件在 [gfx.h](../App/gfx.h) 中定义 `BAND = 16`，复用一块最多 `320 × 16 × 2 = 10,240` 字节的缓冲。

- `render()` 逐带绘制背景、当前页面和提示条。每带生成摘要，与上一帧对应带比较，变化时才调用 `hw_flush()`。强制重绘会使旧摘要失效。
- 触摸命中区域只在第一带登记一次。屏幕转向时更新逻辑宽高和坐标映射，清理旧命中区域，再刷新画面。
- [panel.c](../Board/panel.c) 通过 16 位 FMC 向 LCD 送像素。面板保持原生竖屏方向，由写屏顺序处理旋转。命令地址为 `0x60000000`，数据地址为 `0x60020000`。
- 伙伴页常规刷新间隔 65 ms，罗盘与水平页 75 ms，磁场校准页 125 ms，诊断页 250 ms。交互置脏时可提前刷新。这些是调度间隔，实际帧率还取决于渲染和外设耗时。

## 传感器的数据路径

**探测。** PB6 / PB7 组成软件开漏 I²C。驱动先识别 MPU6050，尝试开启旁路并扫描，必要时降低速率或切换到 MPU 辅助主机。磁力计依次检查 `0x0D`、`0x0C`、`0x2C`、`0x1E`，按芯片选择寄存器、轴顺序和比例。总线上出现应答后，还要检查 ID、配置或有效数据。

**姿态。** 驱动约每 20 ms 轮询一次运动数据。滤波后的重力向量先按模块安装方位，再按 UI 转角转换。自动转屏需要稳定姿态、明确的主轴和至少 550 ms 的持续时间。按屏、键盘和校准期间暂停自动切换。

**方位。** 磁场校准在传感器原始坐标中记录三轴极值。有效样本至少 80 个，各轴跨度需在 400 到 12000 内。通过后保存三轴偏置和跨度。测量时先补偿，再把屏幕顶边投影到水平面，计算磁航向并叠加设置的偏角。没有重力数据时提供平面模式。接近竖直或磁场异常时隐藏不可靠的方位。

**测高。** [barometer.h](../App/barometer.h) 用芯片出厂系数补偿原始温度和气压。有效样本约每半秒更新，滤波保留上次结果的 3/4 和新值的 1/4。超过 3 秒没有有效样本时撤下旧值。计算使用同一单位的本地气压 `P` 和海平面气压 `P₀`。

```text
h = 44330 × (1 − (P / P₀)^(1 / 5.255))
P₀ = P / (1 − h / 44330)^5.255
```

第一式估算高度，第二式用于已知海拔校准。`reference_pressure()` 先选用户保存的基准，再选接收时间不足两小时、范围有效的天气 `pressure_msl`，最后选 101325 Pa。内部以 Pa 计算，界面以 hPa 显示。调用路径和数值回放见 [field_replay.py](../Tests/field_replay.py)。

## 两种无线模式

**家庭网络。** STM32 通过 ESP-AT 依次配置工作模式、扫描或加入路由器并获取 IP。成功后安排 SNTP 校时和天气请求。天气主机、坐标和字段位于 [protocol.h](../App/protocol.h)。若移植到其他城市，还要同步修改界面地名、时区处理和自动测高参考来源。

**临时热点。** `net_setup(true)` 切换到设置模式并生成临时网络信息。确认实际 AP 地址后开启本地 HTTP 服务。网页通过 `GET /` 获取固件中的 gzip 内容，设置通过 `POST /api/` 提交。接口检查热点状态、有效期、Host、请求格式和配对码。读取状态的响应不返回保存的 Wi-Fi 密码。

| 表单操作 | 作用 |
| --- | --- |
| `read` | 读取设备设置、传感器状态和剩余热点时间 |
| `profile` | 保存设备名、主题、转向、安装方向、磁轴、偏角、熄屏、刷新周期与气压基准 |
| `wifi` / `forget` | 设置或忘记家庭网络。退出热点模式后尝试新连接 |
| `time` | 以电脑端提交的时间设置设备时钟 |

设备端只在本地热点模式提供设置页面。若仅想调试网页，执行[测试文档](TESTS.md)中的 ARM 仿真步骤后，运行 `python Tests/portal_bench.py --serve`。使用终端打印的回环地址和模拟配对码，不要输入任何真实网络凭据。

## 存储布局

| 地址范围 | 容量 | 作用 |
| --- | ---: | --- |
| `0x08000000–0x0807DFFF` | 504 KiB | 应用、字模、外壳与压缩网页 |
| `0x0807E000–0x0807EFFF` | 4 KiB | 设置槽 A |
| `0x0807F000–0x0807FFFF` | 4 KiB | 设置槽 B |
| `0x20000000–0x20017FFF` | 96 KiB | 链接脚本分配的运行 RAM |

[GCC 链接脚本](../GCC/STM32G474VE.ld) 与 [Keil 分散加载文件](../MDK-ARM/LUMI.sct) 都为末尾配置区留出空间。存储层核对器件 Flash 容量，并处理不同 Bank 模式下的擦除页。两个槽起点相隔 4096 字节，单次记录限制在 2048 字节以内。

配置记录包含结构版本、序号、设置和 CRC32。相同设置会跳过写入。新记录写入另一槽并通过回读校验后才切换。开机选择有效且更新的记录，同时支持读取尚无气压基准字段的旧版配置。CRC 用于检测损坏，密码仍以明文保存。

## 修改界面资源

| 修改内容 | 再生成命令 | 输出 |
| --- | --- | --- |
| [配置网页](../Web/index.html) | `python Tools/web_asset.py` | `App/portal_gz.h` |
| 机械猫外壳几何 | `python Tools/shell_asset.py` | `App/shell_rom.h` |
| 新增中文或字体 | `python Tools/fonts.py --cjk "NotoSansSC-VF.ttf"` | `App/font_data.h` |
| 横竖屏截图 | `python Tools/build.py sim` 后运行 `python Tools/frames.py` | `Docs/screens/` 与静态拼图 |

字模脚本依赖 Pillow、NumPy 和 Noto Sans SC 可变字体，`--cjk` 指向本机字体文件。Chakra Petch 字体随项目提供。外壳生成脚本依赖 NumPy。已生成的头文件随仓库提交，常规编译不需要重新生成。每次修改网页后应重新嵌入并重编固件，再用 [portal_bench.py](../Tests/portal_bench.py) 检查源文件与设备返回内容的一致性。

[继续阅读测试记录](TESTS.md) · [返回项目首页](../README.md)
