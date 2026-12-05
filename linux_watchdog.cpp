#include "linux_watchdog.h"

#include <cerrno>
#include <cstring>

#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/watchdog.h>
#endif

namespace {

QString watchdogError(const QString &operation, int errorCode)
{
    return QString("%1: %2").arg(operation, QString::fromLocal8Bit(std::strerror(errorCode)));
}

#ifdef Q_OS_LINUX
const char *watchdogDevices[] = {"/dev/watchdog0", "/dev/watchdog"};
#endif

} // namespace

LinuxWatchdog::~LinuxWatchdog()
{
    stop();
}

bool LinuxWatchdog::isRunning() const
{
    return fd >= 0;
}

bool LinuxWatchdog::start(int requestedSeconds, int *actualSeconds, QString *error)
{
    if (requestedSeconds <= 0) {
        if (error) {
            *error = "看门狗超时时间必须大于 0 秒";
        }
        return false;
    }

    if (fd >= 0) {
        QString stopError;
        if (!stop(&stopError)) {
            if (error) {
                *error = QString("已有看门狗无法安全停止：%1").arg(stopError);
            }
            return false;
        }
    }

#ifdef Q_OS_LINUX
    int openError = ENOENT;
    for (const char *device : watchdogDevices) {
        fd = ::open(device, O_WRONLY | O_CLOEXEC);
        if (fd >= 0) {
            break;
        }
        openError = errno;
    }
    if (fd < 0) {
        if (error) {
            *error = watchdogError("无法打开 /dev/watchdog", openError);
        }
        return false;
    }

    int timeout = requestedSeconds;
    if (::ioctl(fd, WDIOC_SETTIMEOUT, &timeout) < 0) {
        const int setError = errno;
        QString stopError;
        const bool stopped = stop(&stopError);
        if (error) {
            *error = watchdogError("设置看门狗超时时间失败", setError);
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
#else
    Q_UNUSED(requestedSeconds);
    Q_UNUSED(actualSeconds);
    if (error) {
        *error = "看门狗接口仅支持 Linux";
    }
    return false;
#endif
}

bool LinuxWatchdog::keepAlive(QString *error)
{
    if (fd < 0) {
        if (error) {
            *error = "看门狗尚未启动";
        }
        return false;
    }

#ifdef Q_OS_LINUX
    if (::ioctl(fd, WDIOC_KEEPALIVE, 0) < 0) {
        if (error) {
            *error = watchdogError("喂狗失败", errno);
        }
        return false;
    }
    return true;
#else
    return false;
#endif
}

bool LinuxWatchdog::stop(QString *error)
{
    if (fd < 0) {
        return true;
    }

#ifdef Q_OS_LINUX
    int disable = WDIOS_DISABLECARD;
    const int disableResult = ::ioctl(fd, WDIOC_SETOPTIONS, &disable);
    const int disableError = disableResult < 0 ? errno : 0;

    // "V" is the standard magic-close sequence. It disarms the watchdog on
    // drivers that support magic close and is harmless on most other drivers.
    const ssize_t magicResult = ::write(fd, "V", 1);
    const int magicError = magicResult < 0 ? errno : 0;
    closeDevice();

    if (disableResult < 0 && magicResult < 0) {
        if (error) {
            *error = QString("关闭看门狗失败，设备可能启用了 nowayout（%1；%2）")
                         .arg(QString::fromLocal8Bit(std::strerror(disableError)),
                              QString::fromLocal8Bit(std::strerror(magicError)));
        }
        return false;
    }
    return true;
#else
    closeDevice();
    return true;
#endif
}

void LinuxWatchdog::closeDevice()
{
#ifdef Q_OS_LINUX
    if (fd >= 0) {
        ::close(fd);
    }
#endif
    fd = -1;
}
