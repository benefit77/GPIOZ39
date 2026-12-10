#include "z39_device.h"

#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <linux/watchdog.h>

#include "sio_gpio.h"

struct Z39Device::Private
{
    int gpioFd = -1;
    int watchdogFd = -1;
};

namespace {

constexpr int LayoutProbeIndex = Z39Device::OutputCount + Z39Device::InputCount - 1;
const char *watchdogDevices[] = {"/dev/watchdog0", "/dev/watchdog"};

QString systemError(const QString &operation, int errorCode)
{
    return QString("%1: %2").arg(operation, QString::fromLocal8Bit(std::strerror(errorCode)));
}

void closeWatchdogFd(int &fd)
{
    if (fd >= 0) {
        ::close(fd);
    }
    fd = -1;
}

} // namespace

Z39Device::Z39Device()
    : d(new Private)
{
}

Z39Device::~Z39Device()
{
    close();
    delete d;
    d = nullptr;
}

bool Z39Device::open(QString *error)
{
    if (isOpen()) {
        return true;
    }

    d->gpioFd = ::open("/dev/xc_gpio", O_RDWR | O_CLOEXEC);
    if (d->gpioFd < 0) {
        if (error) {
            *error = systemError("无法打开 /dev/xc_gpio", errno);
        }
        return false;
    }

    // Reject the old 8-index driver before any write can reach an unrelated pin.
    unsigned char probe = static_cast<unsigned char>(LayoutProbeIndex);
    if (::ioctl(d->gpioFd, GET_GPIO_LEVEL, &probe) < 0) {
        const int probeError = errno;
        close();
        if (error) {
            *error = QString("当前驱动不支持 Z39 的 8 DO + 8 DI 索引（%1）；"
                             "请加载本项目 driver/ 下的驱动")
                         .arg(QString::fromLocal8Bit(std::strerror(probeError)));
        }
        return false;
    }
    return true;
}

void Z39Device::close()
{
    QString ignored;
    watchdogStop(&ignored);
    if (d->gpioFd >= 0) {
        ::close(d->gpioFd);
        d->gpioFd = -1;
    }
}

bool Z39Device::isOpen() const
{
    return d && d->gpioFd >= 0;
}

QString Z39Device::interfaceName() const
{
    return "/dev/xc_gpio";
}

bool Z39Device::setOutput(int channel, bool high, QString *error)
{
    if (channel < 0 || channel >= OutputCount) {
        if (error) {
            *error = QString("无效的输出通道: %1").arg(channel);
        }
        return false;
    }
    if (!isOpen()) {
        if (error) {
            *error = "GPIO 设备尚未打开";
        }
        return false;
    }

    unsigned char pinIndex = static_cast<unsigned char>(channel);
    const unsigned long request = high ? SET_GPIO_HIGHLEVEL : SET_GPIO_LOWLEVEL;
    if (::ioctl(d->gpioFd, request, &pinIndex) < 0) {
        if (error) {
            *error = systemError(QString("设置 GPIO%1 失败").arg(outputPin(channel)), errno);
        }
        return false;
    }
    return true;
}

bool Z39Device::readPin(int pinIndex, bool *high, QString *error) const
{
    if (!high) {
        if (error) {
            *error = "读取 GPIO 时未提供结果缓冲区";
        }
        return false;
    }
    if (pinIndex < 0 || pinIndex >= OutputCount + InputCount) {
        if (error) {
            *error = QString("无效的 GPIO 索引: %1").arg(pinIndex);
        }
        return false;
    }
    if (!isOpen()) {
        if (error) {
            *error = "GPIO 设备尚未打开";
        }
        return false;
    }

    unsigned char pin = static_cast<unsigned char>(pinIndex);
    if (::ioctl(d->gpioFd, GET_GPIO_LEVEL, &pin) < 0) {
        if (error) {
            *error = systemError(QString("读取 GPIO 索引 %1 失败").arg(pinIndex), errno);
        }
        return false;
    }
    *high = pin != 0;
    return true;
}

bool Z39Device::watchdogStart(int requestedSeconds, int *actualSeconds, QString *error)
{
    if (requestedSeconds <= 0) {
        if (error) {
            *error = "看门狗超时时间必须大于 0 秒";
        }
        return false;
    }

    if (d->watchdogFd >= 0) {
        QString stopError;
        if (!watchdogStop(&stopError)) {
            if (error) {
                *error = QString("已有看门狗无法安全停止：%1").arg(stopError);
            }
            return false;
        }
    }

    int openError = ENOENT;
    for (const char *device : watchdogDevices) {
        d->watchdogFd = ::open(device, O_WRONLY | O_CLOEXEC);
        if (d->watchdogFd >= 0) {
            break;
        }
        openError = errno;
    }
    if (d->watchdogFd < 0) {
        if (error) {
            *error = systemError("无法打开 /dev/watchdog", openError);
        }
        return false;
    }

    int timeout = requestedSeconds;
    if (::ioctl(d->watchdogFd, WDIOC_SETTIMEOUT, &timeout) < 0) {
        const int setError = errno;
        QString stopError;
        const bool stopped = watchdogStop(&stopError);
        if (error) {
            *error = systemError("设置看门狗超时时间失败", setError);
            if (!stopped) {
                *error += QString("；%1").arg(stopError);
            }
        }
        return false;
    }
    if (actualSeconds) {
        *actualSeconds = timeout;
    }
    return true;
}

bool Z39Device::watchdogKeepAlive(QString *error)
{
    if (d->watchdogFd < 0) {
        if (error) {
            *error = "看门狗尚未启动";
        }
        return false;
    }
    if (::ioctl(d->watchdogFd, WDIOC_KEEPALIVE, 0) < 0) {
        if (error) {
            *error = systemError("喂狗失败", errno);
        }
        return false;
    }
    return true;
}

bool Z39Device::watchdogStop(QString *error)
{
    if (d->watchdogFd < 0) {
        return true;
    }

    int disable = WDIOS_DISABLECARD;
    const int disableResult = ::ioctl(d->watchdogFd, WDIOC_SETOPTIONS, &disable);
    const int disableError = disableResult < 0 ? errno : 0;
    const ssize_t magicResult = ::write(d->watchdogFd, "V", 1);
    const int magicError = magicResult < 0 ? errno : 0;
    closeWatchdogFd(d->watchdogFd);

    if (disableResult < 0 && magicResult < 0) {
        if (error) {
            *error = QString("关闭看门狗失败，设备可能启用了 nowayout（%1；%2）")
                         .arg(QString::fromLocal8Bit(std::strerror(disableError)),
                              QString::fromLocal8Bit(std::strerror(magicError)));
        }
        return false;
    }
    return true;
}
