# LUMI 实板观测与回归测试

[项目首页](../README.md) · [硬件与操作](GUIDE.md) · [构建说明](ARCHITECTURE.md)

2026-12-22，北京时间。对象为 ST-12 STM32G474VET6、2.8 英寸触摸屏、GY-87 和板载 ESP-12F。

## 实板证据

实板运行 Keil 编译的程序。通过 CMSIS-DAP 的 SWD 内存访问端口只读核对芯片和中断向量，再按匹配的 AXF 中的 DWARF 信息定位运行数据。建立调试连接时曾观察到系统计时回到启动阶段，原因未确定。下表使用启动完成后同一次连接取得的五组样本。个别 SWD 读事务失败后重读成功。采样期间没有发送下载、擦除、暂停或复位命令。

| 项目 | 实板观察 | 结论 |
|---|---|---|
| I²C | 2C、68、77，PB6 和 PB7 空闲为高 | 沿用 H1 的 39 和 40 脚 |
| MPU6050 | 68，USER_CTRL 00，INT_PIN_CFG 02 | 旁路打开，重力读数有效 |
| QMC5883P | 2C，ID 80，CTRL1 C5，状态 19 | 采样与航向有效。初版只查 0D，漏掉 P 型 |
| BMP180 | 77，ID 55 | 实测气压持续更新 |
| ESP-12F | AT 握手标志为真，网络状态为空闲 | 抓取期间没有连上家庭 Wi-Fi |

下表为固件运行时的抽样。时间是设备启动后毫秒数，XYZ 为未换算的磁场寄存器值。估算海拔列采用设备当时使用的标准气压。未测定绝对方位精度或垂直高度误差。

| 启动后 ms | 磁场采样累计 | X | Y | Z | 滤波气压 hPa | 估算海拔 m |
|---:|---:|---:|---:|---:|---:|---:|
|1305|24|2587|765|−256|1022.52|−77|
|2059|48|2573|742|−237|1022.51|−77|
|4186|112|2093|1194|−578|1022.50|−77|
|6473|181|2208|1103|−570|1022.52|−77|
|8502|241|2175|1181|−595|1022.54|−77|

两次读取的方向角约 286.1° 和 296.5°。磁力计装在当前支架和外壳后，仍需要在现场绕三轴校准。用已知方向对照，必要时在后台设置安装方向、轴映射及磁偏角。

## 天气与估算海拔

电脑按固件的[公开查询地址](https://api.open-meteo.com/v1/forecast?latitude=39.73&longitude=116.34&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m,is_day,pressure_msl&wind_speed_unit=ms&timezone=Asia%2FShanghai)抓取过一次数据。2026-12-22 17 时的大兴区模型数据中，海平面气压为 1025.3 hPa。该地址始终提供最新值。光靠天气服务不会生成本机海拔。

- 在 ARM 仿真中回放同一组传感器值和天气字段，经模拟串口分片发送，基准切换后约 23 m。以模拟已知海拔 33 m 校准，保存再读取仍为 33 m。恢复自动后约 23 m，天气数据超过两小时后回到标准气压，约 −77 m。
- 计算使用 44330 × [1 − (实测气压 / 海平面气压)^(1/5.255)]。气压计每约半秒采一次，采用四分之一新样本权重平滑。3 秒无有效样本后不显示旧值。当地海平面气压变化 1 hPa 可产生约 8 m 的高度差。
- 实际连接家庭路由器、板上访问公网、电脑接入板载热点及真实 RTC 后备供电保持时间，均未在此次只读连接中验证。浏览器测试连接的是本机 ARM 仿真服务。

## 构建与回归

Keil Arm Compiler 6.15 全量编译 0 错误、0 警告。GNU Arm 版本 BIN 为 413008 字节，已核对向量、地址范围、HEX 校验和与 BIN。应用上界是 0x0807E000，末尾 8192 字节为双槽配置区。

| 测试 | 范围 |
|---|---|
| test_core.c | 四种方向共 307200 个触摸坐标，交互、时钟、方向、校准、计算、Flash 中断写、配网、SNTP、公开天气、热点与后台 |
| arm_board.py | 从复位向量执行，模拟 170 MHz 时钟配置、两种显示控制器、FMC 和单双 Bank Flash |
| arm_touch.py | XPT2046 位时序、通道互换与反向、五点校准、冷启动、旋转写屏、旧配置迁移 |
| gy87_bus.py | GPIO 级 I²C 应答、旁路和辅助主机、P / L / HMC 系列、BMP180 / 280、磁溢出、空值、总线故障与恢复 |
| field_replay.py | 使用本次采样值和带海平面气压的天气字段，验证自动和手动测高 |
| portal_bench.py | ARM USART3 中断收发、分片 HTTP、内嵌页面一致性、配对、中文网络名、海平面气压、时间和存储 |

Windows 模拟器和页面预览使用示例数据。浏览器实测仿真配对、读回设备设置、改名、主题、转屏、时间、中文网络名、设置 1025.30 hPa 和清空恢复自动。离线说明的两个试算按钮也分别验证过。

## 发布前复核

从交付文件清单重建独立工程，执行主机测试、GNU Arm 构建、模拟器离屏渲染和下列五组 ARM 仿真。主机测试通过 309,946 次断言，记录 2,014 次 LCD 分块写入。五组 ARM 仿真全部通过，重新生成的 HEX 与 BIN 和随仓库提供的版本逐字节一致。模拟器导出 43 张单页画面。此轮检查未连接实体开发板。

下载后可在根目录比对 [SHA-256 清单](../SHA256SUMS.txt)。以下命令适用于 Windows PowerShell。

~~~powershell
Get-FileHash -Algorithm SHA256 Firmware/LUMI.bin, Firmware/LUMI.hex, Simulator/LUMI_Simulator.exe
~~~

重新编译 Windows 模拟器时，PE 链接时间戳和校验值可能改变。清单用于核对仓库中提供的可执行文件。

## 复现方法

在工程根目录使用 Python 3.9+，先配置 GNU Arm 与主机 GCC。常规固件编译无需仿真依赖。

~~~powershell
python Tools/build.py all
python Tools/frames.py
python -m pip install --target build/arm_emulator_pkgs unicorn==2.1.4 pyelftools==0.33
python Tests/arm_board.py
python Tests/arm_touch.py
python Tests/gy87_bus.py
python Tests/field_replay.py
python Tests/portal_bench.py
~~~

这些脚本默认仅使用 build/LUMI.elf 及模拟内存，不打开真实调试器。若已用 Keil 全量编译，可在每条仿真命令末尾加上两个参数 `build/LUMI.elf MDK-ARM/LUMI/LUMI.axf`。额外使用 `python Tests/portal_bench.py --serve` 可在本机回环地址打开带模拟配对码的测试后台。

## 资料

- 本地开发板资料中 STM32G474VET6 核心板原理图和 05 屏幕触摸示例用于确认接线及控制器。GY-87 资料封面同时标注 MPU6050、QMC5883L 与 BMP180。
- [QST QMC5883P 寄存器及量程](https://www.qstcorp.com/upload/pdf/202512/13-52-19%20QMC5883P%20Datasheet%20Rev.E.pdf) 和 [MPU6050 寄存器说明](https://hw101.tbs1.de/mpu6050/doc/MPU-6000-6050-Register-Map.pdf) 用于核对芯片及总线路径。
- [Bosch BMP180 测量和校准](https://www.mouser.com/datasheet/2/783/BST-BMP180-DS000-1509579.pdf) 及 [Bosch BME280 与 BMP280 寄存器兼容性](https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bme280-ds002.pdf) 用于核对气压驱动。
- [Open-Meteo 文档](https://open-meteo.com/en/docs) 提供天气及海平面气压字段说明。
