# TL-Z39 GPIO 测试程序

同一套 Qt 源码支持 Linux 和 Windows x86/x64。界面包含 8 路 DO、
8 路 DI 和硬件看门狗测试。

Windows 预编译包：

- [Windows x64](https://github.com/benefit77/GPIOZ39/releases/download/windows-latest/GPIOZ39-windows-x64.zip)
- [Windows x86](https://github.com/benefit77/GPIOZ39/releases/download/windows-latest/GPIOZ39-windows-x86.zip)

## 端口对应关系

| 界面端口 | 硬件 GPIO | Linux ioctl 索引 | Windows DLL 索引 |
| --- | --- | --- | --- |
| OUT1-8 | GPIO70-77 | 0-7 | 0,2,4,...,14 |
| IN1-8 | GPIO80-87 | 8-15 | 1,3,5,...,15 |

GPIO 电平没有反相：DO 输出高电平时指示灯亮，输出低电平时指示灯灭。
Windows DLL 的交错索引由程序自动转换，界面始终按 OUT1-8 和 IN1-8 显示。

## Linux

Z39 使用 IT8786 Super I/O，GPIO 通过 `/dev/xc_gpio` 的 ioctl 访问。
压缩包中的原始 Linux 驱动只启用了 8 个交错索引，`driver/` 下的源码
已改为 Linux 使用的 8 个 DO 索引加 8 个 DI 索引。

```bash
sudo apt install build-essential linux-headers-$(uname -r)
make -C driver

sudo rmmod sio_gpio 2>/dev/null
sudo insmod driver/sio_gpio.ko
sudo chmod a+rw /dev/xc_gpio

sudo apt install qtbase5-dev qtbase5-dev-tools
qmake gpio.pro
make -j"$(nproc)"
./gpio
```

看门狗使用 Linux 标准 `/dev/watchdog0` 或 `/dev/watchdog`。如果目标系统
没有标准 watchdog 驱动，GPIO 测试仍可使用，看门狗操作会显示不可用。

## Windows x86/x64

Windows 端动态加载 `Z39-GPIO.zip` 中的厂商 API，项目编号为
`TLZ390 = 46`。程序会根据自身架构选择 DLL：

- x64 使用 `libIoPortx64.dll` 和 `Wbhwdoct64.dll`；
- x86 使用 `libIoPortx86.dll` 和 `Wbhwdoct.dll`；
- 对应的 `WBHWDOCT64.sys` 或 `WBHWDOCT.sys` 是厂商内核驱动。

`gpio.pro` 会在链接后把正确架构的 DLL 和 SYS 文件复制到
`bin\`。程序带有管理员权限清单，运行时 Windows 会请求提升权限。

使用 Qt 5.12 或更新的 Windows Qt Kit 编译：

```bat
qmake gpio.pro
nmake release
```

MinGW Kit 使用：

```bat
qmake gpio.pro
mingw32-make release
```

生成文件位于 `bin\gpio.exe`。必须保证 Qt 程序、`libIoPort` DLL 和
Windows 系统架构一致，不能把 x86 程序与 x64 DLL 混用。

目标电脑还需要安装与程序架构一致的 Microsoft Visual C++
2015-2022 Redistributable。如果要复制到没有安装 Qt 的电脑，先执行：

```bat
windeployqt --release bin\gpio.exe
```

Windows 看门狗超时范围为 1-15300 秒。超过 255 秒时厂商 DLL 使用分钟
计数，因此实际超时时间会向上取整到整分钟。

## 程序文件说明

`gpio` 或 `gpio.exe` 是可执行程序，不是文本文件，不能使用记事本直接
打开。程序已内嵌 Droid Sans Fallback 中文字体，目标机器没有中文字体时
也能正常显示界面。
