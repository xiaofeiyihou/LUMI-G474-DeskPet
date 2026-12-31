# 第三方组件与资料来源

本文件说明 LUMI 使用的上游组件、字体和数据来源。各组件保留其原作者的版权声明和随附许可。仓库公开可见，项目自编部分尚未指定统一的开源许可证。

## STM32 与 Arm

| 组件 | 工程中的位置 | 随附说明 |
| --- | --- | --- |
| Arm CMSIS 内核头文件 | [Drivers/CMSIS/Include](Drivers/CMSIS/Include/) | [Apache License 2.0 全文](Drivers/CMSIS/LICENSE.txt) |
| ST STM32G4 设备支持文件 | [Drivers/CMSIS/Device/ST/STM32G4xx](Drivers/CMSIS/Device/ST/STM32G4xx/) | [ST 设备支持包许可说明](Drivers/CMSIS/Device/ST/STM32G4xx/LICENSE.txt) |
| STM32G4 HAL 驱动 | [Drivers/STM32G4xx_HAL_Driver](Drivers/STM32G4xx_HAL_Driver/) | [ST HAL 许可说明](Drivers/STM32G4xx_HAL_Driver/LICENSE.txt) · [BSD-3-Clause 条款](Drivers/STM32G4xx_HAL_Driver/BSD-3-Clause.txt) |

核心板配套触摸屏例程提供了 CMSIS、HAL、启动文件、系统初始化和 FMC 配置信息。来自 ST 的启动和板级模板保留在 [GCC](GCC/)、[MDK-ARM](MDK-ARM/) 和 [Board](Board/) 中。板级时钟、FMC、引脚和应用链接范围按 ST-12 与 LUMI 设置区适配。请同时阅读各文件的源代码头部。

## 界面字体

- **Chakra Petch SemiBold** 用于界面数字等字形。[字体文件](Tools/Fonts/ChakraPetch-SemiBold.ttf) · [SIL Open Font License 1.1](Tools/Fonts/chakrapetch-OFL.txt)
- **Noto Sans SC** 用于中文字模。仓库包含生成的字模，重新生成需要自行指定可变字体文件。[随附字体许可](Tools/Fonts/notosanssc-OFL.txt)
- [字模生成器](Tools/fonts.py) 将需要的字形转换为固件使用的数据。字体的版权与许可说明也适用于随固件分发的相关字体资源。

## 天气与传感器

北京大兴天气和海平面气压数据由 [Open-Meteo](https://open-meteo.com/) 提供。[天气 API 说明](https://open-meteo.com/en/docs) · [数据许可与署名说明](https://open-meteo.com/en/terms)

天气页面呈现模型格点数据。仓库截图与动画使用模拟输入，测试记录中的历史气压样本单独标注了采集条件。传感器寄存器、气压补偿及参考资料见[测试记录](Docs/TESTS.md)。

本仓库没有收录整套开发板资料、厂商数据手册、商用 IDE、调试器驱动或 ESP 的 AT 固件。
