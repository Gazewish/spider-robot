# ESP8266 四足仿生蜘蛛机器人 (spider-robot)

基于 ESP8266 (ESP-12F) 的四足舵机蜘蛛机器人固件与配套 Android Wi-Fi 遥控应用。

## 项目结构

- `firmware/`：ESP8266 Arduino 固件（`ap4z.ino`），实现 Wi-Fi AP 控制与舵机步态动作
- `verify/`：PC 端 C++ Mock 仿真验证代码（`test_ap4z.cpp`），无需硬件即可回归验证步态逻辑
- `android-controller/`：Android 端 Wi-Fi 实时遥控 App
