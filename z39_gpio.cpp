#include "z39_gpio.h"

#include <cerrno>
#include <cstring>

#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "sio_gpio.h"
#endif

namespace {

constexpr int OutputFirstIndex = 0;
constexpr int OutputFirstHardwarePin = 70;
constexpr int InputFirstHardwarePin = 80;
constexpr int LayoutProbeIndex = Z39Gpio::OutputCount + Z39Gpio::InputCount - 1;

QString deviceError(const QString &operation, int errorCode)
{
    return QString("%1: %2").arg(operation, QString::fromLocal8Bit(std::strerror(errorCode)));
}

} // namespace

Z39Gpio::Z39Gpio() = default;

Z39Gpio::~Z39Gpio()
{
    close();
}

bool Z39Gpio::open(QString *error)
{
    if (fd >= 0) {
        return true;
    }

#ifdef Q_OS_LINUX
    fd = ::open("/dev/xc_gpio", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        if (error) {
            *error = deviceError("无法打开 /dev/xc_gpio", errno);
        }
        return false;
    }

    /*
     * The official 240829 driver only accepts indexes 0..7. Probe the last
     * DI index before allowing writes so an old module cannot accidentally
     * drive GPIO36/23 through the obsolete 4DO/4DI mapping.
     */
    unsigned char probe = static_cast<unsigned char>(LayoutProbeIndex);
    if (::ioctl(fd, GET_GPIO_LEVEL, &probe) < 0) {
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
#else
    if (error) {
        *error = "Z39 GPIO 接口仅支持 Linux";
    }
    return false;
#endif
}

void Z39Gpio::close()
{
#ifdef Q_OS_LINUX
    if (fd >= 0) {
        ::close(fd);
    }
#endif
    fd = -1;
}

bool Z39Gpio::isOpen() const
{
    return fd >= 0;
}

bool Z39Gpio::setOutput(int channel, bool high, QString *error)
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

#ifdef Q_OS_LINUX
    unsigned char pinIndex = static_cast<unsigned char>(OutputFirstIndex + channel);
    const unsigned long request = high ? SET_GPIO_HIGHLEVEL : SET_GPIO_LOWLEVEL;
    if (::ioctl(fd, request, &pinIndex) < 0) {
        if (error) {
            *error = deviceError(QString("设置 GPIO%1 失败").arg(outputPin(channel)), errno);
        }
        return false;
    }
    return true;
#else
    Q_UNUSED(high);
    return false;
#endif
}

bool Z39Gpio::readPin(int pinIndex, bool *high, QString *error) const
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

#ifdef Q_OS_LINUX
    unsigned char pin = static_cast<unsigned char>(pinIndex);
    if (::ioctl(fd, GET_GPIO_LEVEL, &pin) < 0) {
        if (error) {
            *error = deviceError(QString("读取 GPIO 索引 %1 失败").arg(pinIndex), errno);
        }
        return false;
    }
    *high = pin != 0;
    return true;
#else
    Q_UNUSED(pinIndex);
    return false;
#endif
}

int Z39Gpio::outputPin(int channel)
{
    return OutputFirstHardwarePin + channel;
}

int Z39Gpio::inputPin(int channel)
{
    return InputFirstHardwarePin + channel;
}
