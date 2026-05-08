# ESP-NOW UART 无线通信系统

[English](#english-version) | 中文

## 项目简介

这是一个基于 ESP32-S3 微控制器的无线通信解决方案，利用 ESP-NOW 协议在两个或多个不同的网络中进行低功耗、低延迟的无线消息传输。该系统通过 UART 串口接收来自一个设备的数据，并通过 ESP-NOW 无线协议将其广播到网络中的所有节点，实现跨网络的消息转发。

## 核心特性

- ✅ **无线通信**：使用 ESP-NOW 协议实现点对多点通信，无需传统 WiFi 或蓝牙连接
- ✅ **低功耗**：ESP-NOW 协议设计用于低功耗应用
- ✅ **低延迟**：无线消息传输延迟极低，适合实时应用
- ✅ **UART 接口**：支持通过 UART 串口与外部设备通信
- ✅ **多节点网络**：支持一个主节点和多个从节点的网络拓扑
- ✅ **别名管理**：支持为 MAC 地址设置易记的别名
- ✅ **数据包重传**：可配置数据包重传机制以提高可靠性
- ✅ **本地存储**：使用 NVS（非易失性存储）持久化设备别名配置

## 硬件依赖

### 必需硬件
- **MCU 芯片**：ESP32-S3（或兼容的 ESP32 系列）
- **最少数量**：2 块开发板（1 块作为发送端，至少 1 块作为接收端）

### 支持的硬件平台
- ESP32 系列所有开发板（ESP32、ESP32-S2、ESP32-S3、ESP32-C3、ESP32-C6 等）
- 推荐：搭载 ESP32-S3 芯片的开发板

### 可选硬件
- USB 转 UART 模块（用于 UART 调试和通信）
- 天线（用于改善无线信号接收）

## 软件依赖

### 系统要求
- **操作系统**：Linux、macOS 或 Windows
- **Python**：3.7 或更高版本
- **工具链**：ESP-IDF 工具链

### 开发框架与库
| 依赖项 | 版本要求 | 说明 |
|------|--------|------|
| ESP-IDF | >= 4.4 | Espressif 官方 IoT 开发框架 |
| esp-now | 2.* | 用于 ESP-NOW 无线通信的官方库 |
| FreeRTOS | ESP-IDF 内置 | 实时操作系统 |
| CMake | >= 3.5 | 构建系统 |

### 编译构建
```bash
# 克隆或下载项目
cd esp-now-uart

# 设置 ESP-IDF 环境（如未设置）
. $IDF_PATH/export.sh

# 配置项目（可选，用于修改重传次数等参数）
idf.py menuconfig

# 编译项目
idf.py build

# 烧录固件到设备
idf.py -p /dev/ttyUSB0 flash

# 查看设备日志
idf.py -p /dev/ttyUSB0 monitor
```

## 主要功能说明

### 1. 无线数据广播
- **主设备（广播端）**：
  - 通过 UART 串口接收用户输入或外部设备的数据
  - 将接收到的数据通过 ESP-NOW 协议广播到网络中的所有已注册节点
  - 支持特定地址或别名的单播通信

- **从设备（接收端）**：
  - 接收来自主设备或其他节点的 ESP-NOW 消息
  - 将接收到的数据通过 UART 串口输出
  - 可同时支持多个设备接收相同的广播消息

### 2. MAC 地址与别名管理

#### 设备发现和注册

**`whois <namestring>` - 设备发现命令**
- 发送广播消息查询网络中是否存在指定名称的设备
- 命令执行：在 UART 串口中提示"Broadcast: whois <namestring>"
- 作用：在设备启动或网络中加入新设备时进行自动发现

**自动应答机制**
- 接收到 `whois <namestring>` 广播消息时：
  - 检查本机的 `myname` 配置
  - 如果 `myname` 等于查询的 `<namestring>`，则立即发送单播回复
  - 回复内容：`iam <namestring> <本机MAC地址>`
  - UART 串口提示："Received broadcast: whois <namestring>" 和 "Replied: iam <namestring> <MAC>"

**自动保存发现的设备**
- 接收到 `iam <namestring> <mac>` 单播回复消息时：
  - 在 UART 串口提示："Received: iam <namestring> <mac>"
  - 自动保存该设备映射到 Flash 中（NVS 存储）
  - 存储格式：key=`<namestring>`, value=`<mac>`
  - 如果 `<namestring>` 已存在，则覆盖旧的 MAC 地址

#### 手动别名管理

```
# 设置本设备名称（重启后生效）
myname set <namestring>

# 查看本设备名称
myname show

# 发送whois查询
whois <namestring>

# 查看已配置的别名
alias list

# 添加别名映射
alias set <alias_name> <mac_address>

# 删除别名
alias del <alias_name>

# 使用别名或 MAC 发送消息
send <alias_name> <message>
send <mac_address> <message>

# 回复最近收到消息的设备
resp <string>
```

### 3. 数据包重传机制
- 可通过 `menuconfig` 配置数据包重传次数
- 更多重传次数可提高可靠性，但会降低吞吐量
- 默认重传次数：5 次

### 4. 命令行接口
支持通过 UART 串口与设备交互的命令行接口（CLI）：
- 发送消息命令
- 别名管理命令
- 设备状态查询
- 网络配置命令

## 软件架构

```
esp-now-uart/
├── main/
│   ├── app_main.c         # 主应用程序入口
│   ├── CMakeLists.txt     # CMake 构建配置
│   ├── Kconfig.projbuild  # 项目配置选项
│   └── idf_component.yml  # 组件依赖定义
├── managed_components/    # 第三方依赖库
│   ├── espressif__esp-now/        # ESP-NOW 协议库
│   └── espressif__cmake_utilities/ # CMake 工具库
├── CMakeLists.txt         # 项目总体构建配置
├── sdkconfig              # SDK 配置文件
└── build/                 # 编译输出目录
```

## 工作原理

### 通信流程图
```
User1                                                                     User2
  │                                                                        │
  │ UART                                                              UART │
  │ (串口通信)                                                  (串口通信) │
  │                                                                        │
  ▼                                                                        ▼
┌──────────────────┐        ESP-NOW               ┌──────────────────┐
│  ESP32-S3        │      (无线信号)                                │  ESP32-S3        │
│   Dongle1        │                  ◄─────────────►│   Dongle2        │
│                  │   点对点通信                                   │                  │
│  - 接收 UART     │   (可靠/低功耗)                                │  - 接收 UART     │
│  - 转发 ESP-NOW  │   距离：100-200m                               │  - 转发 ESP-NOW  │
│  - 处理数据      │   延迟：< 10ms                                 │  - 处理数据      │
└──────────────────┘                              └──────────────────┘
       △                                                                            △
       │                                                                            │
       └────────── 可双向通信 ──────────────────────┘
                (消息互相转发)
```

## 应用场景

1. **无线传感器网络**：多个传感器节点通过无线方式上报数据到中心节点
2. **智能家居系统**：低功耗设备间的无线通信
3. **工业物联网**：远距离、多节点的数据收集和转发
4. **户外监测系统**：GPS 定位设备、环境监测设备等间的无线通信
5. **跨网络数据桥接**：连接两个独立的无线网络

## 配置说明

### 通过 menuconfig 配置
```bash
idf.py menuconfig
```

可配置的选项：
- **重传次数** (`RETRY_NUM`)：默认 5 次，范围 1-15 次
  - 值越大，消息可靠性越高，但吞吐量越低
  - 值越小，吞吐量越高，但消息可能丢失

### sdkconfig 文件
项目包含预配置的 `sdkconfig` 和 `sdkconfig.defaults` 文件，包含了针对 ESP32-S3 的优化配置。

## 性能指标

- **通信距离**：典型环境下 100-200 米（取决于天线和环境干扰）
- **数据速率**：最高 1 Mbps
- **消息延迟**：< 10ms（单向）
- **支持节点数**：最多 20 个节点
- **功耗**：ESP-NOW 模式下极低功耗（10-100mW）

## 故障排除

### 问题：无法连接设备
- 检查 USB 驱动程序是否正确安装
- 确认设备的串口号：`ls /dev/ttyUSB*` (Linux/Mac) 或 设备管理器 (Windows)
- 尝试使用不同的 USB 线缆

### 问题：接收不到消息
- 确认所有设备已成功烧录固件
- 检查发送设备是否正确输入命令
- 增加重传次数（`menuconfig` → `RETRY_NUM`）
- 调整设备摆放位置，避免障碍物遮挡

### 问题：编译错误
- 确认 ESP-IDF 版本 >= 4.4：`idf.py --version`
- 清理构建目录：`idf.py fullclean`
- 重新编译：`idf.py build`

## 开发工具

- **IDE**：VS Code + ESP-IDF 扩展 或 ESP-IDF 官方 IDE
- **编译器**：xtensa-esp32s3-elf-gcc
- **调试工具**：UART 监视器、GDB 调试器

## 许可证

本项目遵循 Public Domain (或 CC0 许可)，详见源代码文件头注释。

## 参考资源

- [ESP-IDF 官方文档](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/index.html)
- [ESP-NOW 官方文档](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/network/esp_now.html)
- [ESP32-S3 技术规格书](https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_cn.pdf)

---

# English Version

## Project Overview

This is a wireless communication solution based on the ESP32-S3 microcontroller that leverages the ESP-NOW protocol for low-power, low-latency wireless message transmission between multiple networks. The system receives data from one device through a UART serial port and broadcasts it to all nodes in the network via the ESP-NOW wireless protocol, enabling cross-network message forwarding.

## Key Features

- ✅ **Wireless Communication**: Uses ESP-NOW protocol for point-to-multipoint communication without traditional WiFi or Bluetooth
- ✅ **Low Power**: ESP-NOW protocol designed for low-power applications
- ✅ **Low Latency**: Wireless message transmission with minimal delay, suitable for real-time applications
- ✅ **UART Interface**: Support for communication with external devices via UART serial port
- ✅ **Multi-node Network**: Supports network topology with one master node and multiple slave nodes
- ✅ **Alias Management**: Support for assigning memorable aliases to MAC addresses
- ✅ **Packet Retransmission**: Configurable packet retransmission mechanism for improved reliability
- ✅ **Persistent Storage**: Uses NVS (Non-Volatile Storage) to persist device alias configurations

## Hardware Requirements

### Essential Hardware
- **MCU Chip**: ESP32-S3 (or compatible ESP32 series)
- **Minimum Quantity**: 2 development boards (1 as transmitter, at least 1 as receiver)

### Supported Hardware Platforms
- All ESP32 series development boards (ESP32, ESP32-S2, ESP32-S3, ESP32-C3, ESP32-C6, etc.)
- Recommended: Development boards with ESP32-S3 chip

### Optional Hardware
- USB-to-UART module (for UART debugging and communication)
- Antenna (for improving wireless signal reception)

## Software Dependencies

### System Requirements
- **Operating System**: Linux, macOS, or Windows
- **Python**: 3.7 or higher
- **Toolchain**: ESP-IDF toolchain

### Development Framework and Libraries
| Dependency | Version | Description |
|-----------|---------|-------------|
| ESP-IDF | >= 4.4 | Espressif official IoT development framework |
| esp-now | 2.* | Official library for ESP-NOW wireless communication |
| FreeRTOS | Built-in ESP-IDF | Real-time operating system |
| CMake | >= 3.5 | Build system |

### Build and Compile
```bash
# Clone or download the project
cd esp-now-uart

# Setup ESP-IDF environment (if not already set)
. $IDF_PATH/export.sh

# Configure project (optional, to modify retransmission count, etc.)
idf.py menuconfig

# Build the project
idf.py build

# Flash firmware to device
idf.py -p /dev/ttyUSB0 flash

# View device logs
idf.py -p /dev/ttyUSB0 monitor
```

## Main Features

### 1. Wireless Data Broadcasting
- **Master Device (Transmitter)**:
  - Receives data from users or external devices via UART serial port
  - Broadcasts received data to all registered nodes via ESP-NOW protocol
  - Supports unicast communication to specific addresses or aliases

- **Slave Devices (Receivers)**:
  - Receive ESP-NOW messages from master or other nodes
  - Output received data via UART serial port
  - Can simultaneously support multiple devices receiving the same broadcast message

### 2. MAC Address and Alias Management

#### Device Discovery and Registration

**`whois <namestring>` - Device Discovery Command**
- Sends a broadcast message to query if a device with the specified name exists in the network
- Command execution: Displays "Broadcast: whois <namestring>" on UART serial port
- Purpose: Automatically discover devices during startup or when new devices join the network

**Automatic Reply Mechanism**
- When receiving `whois <namestring>` broadcast message:
  - Check the device's `myname` configuration
  - If `myname` matches the queried `<namestring>`, send a unicast reply immediately
  - Reply content: `iam <namestring> <device's MAC address>`
  - UART serial port displays: "Received broadcast: whois <namestring>" and "Replied: iam <namestring> <MAC>"

**Auto-save Discovered Devices**
- When receiving `iam <namestring> <mac>` unicast reply message:
  - Display on UART serial port: "Discovered device: iam <namestring> <mac>"
  - Automatically save device mapping to Flash (NVS storage)
  - Storage format: key=`<namestring>`, value=`<mac>`
  - If `<namestring>` already exists, overwrite the old MAC address

#### Manual Alias Management

```
# Set this device's name (takes effect after restart)
myname set <namestring>

# View this device's name
myname show

# Send whois query
whois <namestring>

# View configured aliases
alias list

# Add alias mapping
alias set <alias_name> <mac_address>

# Delete alias
alias del <alias_name>

# Send message using alias or MAC
send <alias_name> <message>
send <mac_address> <message>

# Reply to last received peer
resp <string>
```

### 3. Packet Retransmission Mechanism
- Configure packet retransmission count via `menuconfig`
- More retransmissions improve reliability but reduce throughput
- Default retransmission count: 5

### 4. Command Line Interface
Supports CLI interaction through UART serial port:
- Send message commands
- Alias management commands
- Device status queries
- Network configuration commands

## Software Architecture

```
esp-now-uart/
├── main/
│   ├── app_main.c         # Main application entry
│   ├── CMakeLists.txt     # CMake build configuration
│   ├── Kconfig.projbuild  # Project configuration options
│   └── idf_component.yml  # Component dependency definition
├── managed_components/    # Third-party dependency libraries
│   ├── espressif__esp-now/        # ESP-NOW protocol library
│   └── espressif__cmake_utilities/ # CMake utilities
├── CMakeLists.txt         # Overall project build configuration
├── sdkconfig              # SDK configuration file
└── build/                 # Build output directory
```

## How It Works

### Communication Flow Diagram
```
User1                                                      User2
  │                                                          │
  │ UART                                                UART │
  │ (Serial Communication)                     (Serial Communication)
  │                                                          │
  ▼                                                          ▼
┌──────────────────┐        ESP-NOW               ┌──────────────────┐
│  ESP32-S3        │      (Wireless)                                │  ESP32-S3        │
│   Dongle1        │◄──────────────────────►│   Dongle2        │
│                  │   Point-to-Point                               │                  │
│  - Receive UART  │   (Reliable/Low-Power)                         │  - Receive UART  │
│  - Forward       │   Range: 100-200m                              │  - Forward       │
│    ESP-NOW       │   Latency: < 10ms                              │    ESP-NOW       │
│  - Process data  │                                                │  - Process data  │
└──────────────────┘                              └──────────────────┘
       △                                                                     △
       │                                                                     │
       └────── Bidirectional Communication ──────────────┘
              (Messages relay to each other)
```

## Use Cases

1. **Wireless Sensor Networks**: Multiple sensor nodes report data to central node via wireless
2. **Smart Home Systems**: Low-power device-to-device wireless communication
3. **Industrial IoT**: Long-distance, multi-node data collection and forwarding
4. **Outdoor Monitoring Systems**: GPS devices, environmental sensors, etc. wireless communication
5. **Cross-Network Data Bridging**: Connecting two independent wireless networks

## Configuration

### Configure via menuconfig
```bash
idf.py menuconfig
```

Configurable options:
- **Retransmission Count** (`RETRY_NUM`): Default 5, range 1-15
  - Higher values improve reliability but reduce throughput
  - Lower values increase throughput but may lose messages

### sdkconfig File
The project includes pre-configured `sdkconfig` and `sdkconfig.defaults` files with optimizations for ESP32-S3.

## Performance Metrics

- **Communication Range**: Typical 100-200 meters (depends on antenna and environmental interference)
- **Data Rate**: Up to 1 Mbps
- **Message Latency**: < 10ms (one-way)
- **Supported Nodes**: Up to 20 nodes
- **Power Consumption**: Extremely low in ESP-NOW mode (10-100mW)

## Troubleshooting

### Issue: Cannot connect to device
- Check if USB driver is properly installed
- Verify device serial port: `ls /dev/ttyUSB*` (Linux/Mac) or Device Manager (Windows)
- Try a different USB cable

### Issue: Not receiving messages
- Confirm all devices have firmware successfully flashed
- Verify transmitter is inputting commands correctly
- Increase retransmission count (`menuconfig` → `RETRY_NUM`)
- Adjust device placement to avoid obstacles blocking signal

### Issue: Compilation errors
- Confirm ESP-IDF version >= 4.4: `idf.py --version`
- Clean build directory: `idf.py fullclean`
- Rebuild: `idf.py build`

## Development Tools

- **IDE**: VS Code + ESP-IDF extension or ESP-IDF official IDE
- **Compiler**: xtensa-esp32s3-elf-gcc
- **Debugging Tools**: UART monitor, GDB debugger

## License

This project is in the Public Domain (or CC0 licensed), see source file headers for details.

## References

- [ESP-IDF Official Documentation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/index.html)
- [ESP-NOW Official Documentation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/network/esp_now.html)
- [ESP32-S3 Datasheet](https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_en.pdf)
