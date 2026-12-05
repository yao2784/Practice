# STM32 智能温控风扇（FreeRTOS）

基于 **STM32F103C8T6** 的温控风扇固件：AHT20 采集温湿度，温度超过设定阈值后通过 DRV8833 驱动风扇，红外反射式传感器测转速，OLED + 旋钮构成本地交互界面，并通过串口与上位机进行二进制协议通信。

- MCU：STM32F103C8T6（LQFP48，72 MHz）
- 框架：FreeRTOS + CMSIS-RTOS v2（CubeMX 生成）
- IDE：Keil MDK-ARM 5
- 配置源：`practice.ioc`（STM32CubeMX）

## 功能特性

- **温湿度采集**：AHT20（I2C1，400 kHz），约 1 s 一个采样周期
- **温控启停**：启动阈值 24.0 ~ 28.0 ℃ 可调，步进 0.5 ℃；超阈值启动，回落后停机
- **自动调速**：`PWM = 20% + (T − 阈值) / 0.5 ℃ × 5%`，上限 100%，即高于阈值 8 ℃ 到达满速
- **手动调速**：15% ~ 100% 直接给定占空比
- **湿度告警**：阈值 30 ~ 75 %RH 可调
- **本地 UI**：0.96" OLED 两页面（实时状态 / 参数设置），EC11 旋钮 + 按键操作
- **转速测量**：红外光电测速，4 桨叶，2 s 滑窗输出，500 ms 无脉冲判停转
- **风扇状态机**：待机 → 启动中（2 s 宽限） → 运行 / 测速故障
- **上位机协议**：读参数、写参数、状态回读、错误码应答，带序号与校验
- **蓝牙预留**：USART3 @9600 作为第二路收发通道

## 硬件资源

| 外设 | 引脚 | 用途 |
| --- | --- | --- |
| TIM2 CH1/CH2 | PA0 / PA1 | 10 kHz PWM → DRV8833 → 两线直流风扇（100 级占空比） |
| TIM1 CH1/CH2 | PA8 / PA9 | 编码器接口 → 旋钮 |
| TIM4 CH3 / CH4 | PB8（CH4 为 indirect，借用 TI3） | 红外测速：上升沿 / 下降沿双捕获 |
| USART2 | PA2 / PA3 | 上位机串口，115200 8N1（板载 USB 转串口） |
| USART3 | — | 蓝牙模块通道，9600 8N1 |
| I2C1 | PB6 / PB7 | AHT20 温湿度传感器（Fast Mode） |

## 软件架构

```
                 ┌──────────────┐
 AHT20 ──I2C1──► │ SensorTask   │──┐
                 └──────────────┘  │  app_update_sensor_state()
                                   ▼
                 ┌───────────────────────────┐
 旋钮/按键 ────► │ InputTask ─► app_ui_state │
                 └───────────────────────────┘
                                   │ app_get_snapshot()
                 ┌───────────────┬─┴─────────────┬──────────────┐
                 ▼               ▼               ▼              ▼
            ScreenTask      UartTask        (上位机应答)   状态机显示
                 ▲
 TIM4 捕获 ─► TachTask ─► app_update_tach_state()
```

| 任务 | 优先级 | 栈 | 职责 |
| --- | --- | --- | --- |
| `InputTask` | 40 (High) | 256 | 统一处理旋钮、按键、上位机写入，串行化配置修改 |
| `SensorTask` | 24 | 256 | AHT20 采样、温控计算、PWM 输出、告警 |
| `KeyTask` / `KnobTask` | 24 | 128 | 按键扫描 / 编码器解码，投递事件后唤醒 InputTask |
| `ScreenTask` | 23 | 128 | OLED 刷新 |
| `TachTask` | — | 256 | 测速采样与串口诊断输出 |
| `UartTask` | 8 (Low) | 256 | 唯一的串口发送出口，消费发送队列 |
| `UartRxTask` | 8 (Low) | 256 | USART2 RX DMA 空闲中断接收、协议解析 |

共享状态集中在 `app/app.c`：写入与快照都在临界区内完成，`config_rev` 用于标识配置版本，`sample_age_ms` 用于判断环境值是否过期（> 3 s 视为无效）。

## 温控策略

```c
if (temperature >= threshold) {
    if (mode == AUTO)
        duty = 20 + (temperature - threshold) / 0.5 * 5;   // 上限 100
    else
        duty = manual_speed;                               // 15 ~ 100
    DRV8833_Forward(duty);
} else {
    DRV8833_Stop();                                        // 占空比 0
}
```

- 自动模式为**纯比例**控制，不含积分，稳态转速会随环境温度漂移。
- 转速闭环（前馈 + PI）尚未实现，设计与参数整定方案见 [docs/tach-and-closed-loop.md](docs/tach-and-closed-loop.md)。

## 转速测量

| 参数 | 值 | 说明 |
| --- | --- | --- |
| `TACH_PPR` | 4 | 4 片桨叶，实测验证 |
| `TACH_TIMER_HZ` | 100 000 | TIM4 PSC=719 → 1 tick = 10 µs |
| `TACH_TIMEOUT_MS` | 500 | 超过即判定停转 |
| `TACH_STABLE_US` | 150 | 软件去抖电平确认 |
| 显示窗口 | 2000 ms | 滑窗计数，屏幕值 |

单周期值（`rpm=` 诊断输出）抖动较大，仅用于调试；屏幕显示值为 2 s 窗口平均，噪声约 ±1.5 rpm。

## 上位机串口协议

帧格式（多字节字段为大端）：

```
偏移  0     1      2      3..4     ...    len-1
    0xAA  len  command  seq     payload  checksum
```

`checksum` = 前面所有字节的 8 位累加和。帧长 6 ~ 32 字节，300 ms 无数据则重同步。

### 命令字

| 命令 | 值 | 长度 | 说明 |
| --- | --- | --- | --- |
| `WRITE` | 0x00 | 9 | 写参数：`pid` + `value` |
| `WRITE_ACK` | 0x01 | 12 | 写应答：`pid` + `result` + 生效值 + `revision` |
| `READ` | 0x02 | 6 | 请求状态快照 |
| `STATUS` | 0x03 | 25 | 状态快照应答 |
| `ERROR` | 0x04 | 8 | 解析失败：原命令 + 错误码 |

### 参数 ID

| PID | 含义 | 范围 | 步进 |
| --- | --- | --- | --- |
| 0 | 启动温度 | 240 ~ 280（×0.1 ℃） | 5 |
| 1 | 湿度阈值 | 30 ~ 75 %RH | 1 |
| 2 | 电机模式 | 0 = 自动，1 = 手动 | — |
| 3 | 手动占空比 | 15 ~ 100 % | 1 |

### 错误码

`0` OK、`1` 未知命令、`2` 长度错误、`3` PID 非法、`4` 超范围、`5` 步进不符、`6` 忙、`7` 内部错误、`8` 序号非法。

`STATUS` 报文依次携带：标志位、温度（×0.1 ℃）、湿度、启动温度、湿度阈值、模式、手动占空比、当前占空比、转速、风扇状态、配置版本号、采样年龄（毫秒）。

## 目录结构

```
practice/
├── app/                应用层：UI、温控、串口协议、任务入口
│   ├── app.c           共享状态、参数校验、快照
│   ├── inputtask.c     旋钮/按键/上位机写入的统一入口
│   ├── sensor.c        采样与温控执行
│   ├── screen.c        OLED 界面
│   ├── tachprint.c     测速采样与诊断输出
│   ├── uart.c          USART2 RX DMA + 协议解析
│   └── uart_tx.c       发送任务与应答组帧
├── lib/                设备驱动：aht20 / drv8833 / oled / key / knob / tach / uart_parser / font
├── Core/               CubeMX 生成的 HAL 初始化与中断
├── Drivers/            STM32 HAL + CMSIS
├── Middlewares/        FreeRTOS
├── MDK-ARM/            Keil 工程（practice.uvprojx）
├── docs/               设计与需求文档
└── practice.ioc        CubeMX 配置
```

## 编译与烧录

1. 用 Keil MDK-ARM 5 打开 `MDK-ARM/practice.uvprojx`
2. `F7` 编译，`F8` 下载（ST-Link）
3. 产物位于 `MDK-ARM/practice/practice.hex`（该目录已被 `.gitignore` 忽略，不纳入版本管理）

如需重新生成初始化代码，用 STM32CubeMX 打开 `practice.ioc`，注意保留 `app/`、`lib/` 下的业务代码。

## 编译开关

在 `app/app.h` 与 `lib/tach.h` 中：

| 宏 | 默认 | 作用 |
| --- | --- | --- |
| `APP_ALARM_UART_ENABLE` | 0 | 向 USART2 输出中文温湿度告警文本 |
| `APP_TACH_UART_ENABLE` | 0 | 输出测速诊断文本 |
| `TACH_EDGE_DIAG_ENABLE` | 0 | 输出逐边沿波形数据（每 500 ms 一批） |

量产配置应全部保持关闭；上位机以二进制帧通信时不依赖这些文本输出。

## 已知限制与后续计划

- [ ] 转速闭环：改用 50 ms 定时窗口 + 周期累加，前馈 + PI 控制，目标 ±20 rpm
- [ ] TIM4 CH4 的 `ICFilter` 仍为 0（CH3 为 8），下降沿未滤波，偶发 `lose_sync`
- [ ] PWM 分辨率由 100 级提升到 3600 级（20 kHz），减小低速段转速台阶
- [ ] 自动模式目前为比例控制，无积分项

## 文档

- [风扇测速与转速闭环设计](docs/tach-and-closed-loop.md)
- [蓝牙温控固件首版需求方案](docs/蓝牙温控固件首版需求方案.md)
- [人工配置清单](人工配置清单.md)

## 许可

本项目暂未声明开源许可证。如需引用或二次分发，请先联系作者。
