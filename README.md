# TL-Z39 GPIO 测试程序

本项目已按 `Z39-GPIO.zip` 中的 TL-Z390 GPIO 地址表和
`TL25-Z39-8786 Linux-GPIO` 接口适配。

## 端口对应关系

| 界面端口 | 硬件 GPIO | 驱动 ioctl 索引 |
| --- | --- | --- |
| OUT1-8 | GPIO70-77 | 0-7 |
| IN1-8 | GPIO80-87 | 8-15 |

DO 电平未反相：GPIO70-77 输出高电平时指示灯亮，输出低电平时指示灯灭。
界面会同时显示实际读回的电平，例如“亮 1（高）”表示高电平，
“灭 0（低）”表示低电平。DI 使用 GPIO80-87 的原始输入电平。

## 驱动说明

Z39 使用 IT8786 Super I/O，GPIO 通过 `/dev/xc_gpio` 的 ioctl 访问，
不能使用旧项目中的 `/sys/class/gpio/gpioN/value`。

压缩包中的原始 Linux 驱动虽然定义了 GPIO70-87，但
`MAX_GPIO_NR` 和 `MAX_GPIO_PIN` 仍限制为 8 个索引，并且按奇偶位
配置输入输出，因此实际只能访问 4 路 DO 和 4 路 DI。`driver/` 下的
源码已改为：

- 索引 0-7 对应 GPIO70-77，全部配置为输出；
- 索引 8-15 对应 GPIO80-87，全部配置为输入；
- 写操作只允许索引 0-7，防止把 DI 误配为 DO。

DO 写入高电平会将对应 GPIO70-77 置 1，此时指示灯亮；写入低电平会置 0，
此时指示灯灭。应用软件没有对 DO 电平做反相处理。

## 编译驱动

目标机需要安装与当前内核完全一致的 Linux headers 和编译工具：

```bash
sudo apt install build-essential linux-headers-$(uname -r)
make -C driver
```

如果原厂的 `sio_gpio` 已加载，先卸载旧模块再加载本次编译的模块：

```bash
sudo rmmod sio_gpio
sudo insmod driver/sio_gpio.ko
sudo chmod a+rw /dev/xc_gpio
```

可用下面的命令确认设备存在：

```bash
ls -l /dev/xc_gpio
dmesg | tail
```

## 编译程序

```bash
sudo apt install qtbase5-dev qtbase5-dev-tools
qmake gpio.pro
make -j"$(nproc)"
./gpio
```

程序需要对 `/dev/xc_gpio` 有读写权限。正式部署时建议使用 udev 规则，
而不是长期保留 `a+rw` 权限。

`gpio` 是 Linux ELF 可执行程序，不是文本文件，不能使用记事本直接打开。
程序已内嵌 Droid Sans Fallback 中文字体，目标机没有中文字体时也能正常
显示界面。在 Linux 终端运行：

```bash
./gpio
```

## 看门狗

看门狗按钮使用 Linux 标准 `/dev/watchdog0` 或 `/dev/watchdog` 接口，
支持设置超时、喂狗和停止。Z39 压缩包只提供了 GPIO 的 Linux 驱动；
如果目标系统没有加载对应的标准 watchdog 驱动，GPIO 测试仍可使用，
看门狗操作会显示设备不可用。

关闭程序时会尝试停止看门狗。如果 watchdog 驱动启用了 `nowayout`，
硬件可能拒绝停止，此时界面会明确显示失败信息。
