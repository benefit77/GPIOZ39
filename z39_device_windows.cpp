#include "z39_device.h"

#include <QCoreApplication>
#include <QDir>
#include <windows.h>

constexpr int VendorProjectZ39 = 46;
constexpr int VendorOutputDirection = 0;
constexpr int VendorInputDirection = 1;
constexpr int VendorTimerSeconds = 0;
constexpr int VendorTimerMinutes = 1;
constexpr int VendorMaxCounter = 255;

struct VendorApi
{
    using InitFn = int (__cdecl *)(HMODULE *, int, unsigned char);
    using DeinitFn = int (__cdecl *)(HMODULE *);
    using SetDirectionFn = int (__cdecl *)(const HMODULE *, int, int);
    using GetLevelFn = int (__cdecl *)(const HMODULE *, int, unsigned char *);
    using SetLevelFn = int (__cdecl *)(const HMODULE *, int, unsigned char);
    using OpenWatchdogFn = int (__cdecl *)(const HMODULE *, unsigned char *);
    using ModWatchdogFn = int (__cdecl *)(const HMODULE *, int, unsigned char);
    using KeepAliveFn = int (__cdecl *)(const HMODULE *);
    using CloseWatchdogFn = int (__cdecl *)(const HMODULE *);

    InitFn init = nullptr;
    DeinitFn deinit = nullptr;
    SetDirectionFn setDirection = nullptr;
    GetLevelFn getLevel = nullptr;
    SetLevelFn setLevel = nullptr;
    OpenWatchdogFn openWatchdog = nullptr;
    ModWatchdogFn modWatchdog = nullptr;
    KeepAliveFn keepAlive = nullptr;
    CloseWatchdogFn closeWatchdog = nullptr;
};

struct Z39Device::Private
{
    HMODULE library = nullptr;
    HMODULE ioHandle = nullptr;
    VendorApi *io = nullptr;
    bool watchdogOpen = false;
};

namespace {

QString windowsError(const QString &operation, DWORD errorCode = GetLastError())
{
    wchar_t *buffer = nullptr;
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM
            | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, errorCode, 0, reinterpret_cast<wchar_t *>(&buffer), 0, nullptr);
    QString detail = length
        ? QString::fromWCharArray(buffer, static_cast<int>(length)).trimmed()
        : QString("Windows 错误码 %1").arg(errorCode);
    if (buffer) {
        LocalFree(buffer);
    }
    return QString("%1: %2").arg(operation, detail);
}

bool resolve(HMODULE library, const char *name, void **target)
{
    *target = reinterpret_cast<void *>(GetProcAddress(library, name));
    return *target != nullptr;
}

bool resolveApi(HMODULE library, VendorApi *api, QString *error)
{
    const bool resolved =
        resolve(library, "libIoPortInit", reinterpret_cast<void **>(&api->init))
        && resolve(library, "libIoPortDeinit", reinterpret_cast<void **>(&api->deinit))
        && resolve(library, "SetGpioPinDerection",
                   reinterpret_cast<void **>(&api->setDirection))
        && resolve(library, "GetGpioPinLevel", reinterpret_cast<void **>(&api->getLevel))
        && resolve(library, "SetGpioPinLevel", reinterpret_cast<void **>(&api->setLevel))
        && resolve(library, "OpenWatchdogTimer",
                   reinterpret_cast<void **>(&api->openWatchdog))
        && resolve(library, "ModWatchdogTimer",
                   reinterpret_cast<void **>(&api->modWatchdog))
        && resolve(library, "WatchdogTimerKeepAlive",
                   reinterpret_cast<void **>(&api->keepAlive))
        && resolve(library, "CloseWatchdogTimer",
                   reinterpret_cast<void **>(&api->closeWatchdog));
    if (!resolved) {
        if (error) {
            *error = "libIoPort DLL 缺少 Z39 GPIO/看门狗导出函数";
        }
        return false;
    }
    return true;
}

int vendorOutputIndex(int channel)
{
    return channel * 2;
}

int vendorInputIndex(int channel)
{
    return channel * 2 + 1;
}

int vendorIndexForCommonPin(int pinIndex)
{
    return pinIndex < Z39Device::OutputCount
        ? vendorOutputIndex(pinIndex)
        : vendorInputIndex(pinIndex - Z39Device::OutputCount);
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

    const bool is64 = sizeof(void *) == 8;
    const QString dllName = is64 ? "libIoPortx64.dll" : "libIoPortx86.dll";
    const QString dllPath = QDir(QCoreApplication::applicationDirPath()).filePath(dllName);
    HMODULE library = LoadLibraryExW(
        reinterpret_cast<LPCWSTR>(dllPath.utf16()), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library) {
        if (error) {
            *error = windowsError(QString("无法加载 %1").arg(dllPath));
        }
        return false;
    }

    auto *api = new VendorApi;
    if (!resolveApi(library, api, error)) {
        delete api;
        FreeLibrary(library);
        return false;
    }

    HMODULE ioHandle = nullptr;
    if (api->init(&ioHandle, VendorProjectZ39, 0) != 0) {
        FreeLibrary(library);
        delete api;
        if (error) {
            *error = windowsError("libIoPortInit 初始化 TLZ390 失败");
        }
        return false;
    }

    for (int channel = 0; channel < OutputCount; ++channel) {
        if (api->setDirection(&ioHandle, vendorOutputIndex(channel),
                              VendorOutputDirection) != 0) {
            api->deinit(&ioHandle);
            FreeLibrary(library);
            delete api;
            if (error) {
                *error = QString("配置 DO%1 输出方向失败").arg(channel + 1);
            }
            return false;
        }
    }
    for (int channel = 0; channel < InputCount; ++channel) {
        if (api->setDirection(&ioHandle, vendorInputIndex(channel),
                              VendorInputDirection) != 0) {
            api->deinit(&ioHandle);
            FreeLibrary(library);
            delete api;
            if (error) {
                *error = QString("配置 DI%1 输入方向失败").arg(channel + 1);
            }
            return false;
        }
    }

    d->library = library;
    d->ioHandle = ioHandle;
    d->io = api;
    return true;
}

void Z39Device::close()
{
    QString ignored;
    watchdogStop(&ignored);

    if (d->io) {
        if (d->ioHandle) {
            d->io->deinit(&d->ioHandle);
        }
        delete d->io;
        d->io = nullptr;
    }
    d->ioHandle = nullptr;
    if (d->library) {
        FreeLibrary(d->library);
        d->library = nullptr;
    }
}

bool Z39Device::isOpen() const
{
    return d && d->library && d->ioHandle && d->io;
}

QString Z39Device::interfaceName() const
{
    return sizeof(void *) == 8 ? "libIoPortx64.dll" : "libIoPortx86.dll";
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
    if (d->io->setLevel(&d->ioHandle, vendorOutputIndex(channel),
                        high ? 1 : 0) != 0) {
        if (error) {
            *error = QString("设置 GPIO%1 失败").arg(outputPin(channel));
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

    unsigned char level = 0;
    if (d->io->getLevel(&d->ioHandle, vendorIndexForCommonPin(pinIndex), &level) != 0) {
        if (error) {
            *error = QString("读取 GPIO 索引 %1 失败").arg(pinIndex);
        }
        return false;
    }
    *high = level != 0;
    return true;
}

bool Z39Device::watchdogStart(int requestedSeconds, int *actualSeconds, QString *error)
{
    if (!isOpen()) {
        if (error) {
            *error = "GPIO/看门狗动态库尚未初始化";
        }
        return false;
    }
    if (requestedSeconds <= 0) {
        if (error) {
            *error = "看门狗超时时间必须大于 0 秒";
        }
        return false;
    }

    int timerMode = VendorTimerSeconds;
    int counter = requestedSeconds;
    if (counter > VendorMaxCounter) {
        timerMode = VendorTimerMinutes;
        counter = (requestedSeconds + 59) / 60;
    }
    if (counter > VendorMaxCounter) {
        if (error) {
            *error = "Windows 看门狗最大超时时间为 15300 秒";
        }
        return false;
    }

    if (d->watchdogOpen) {
        QString stopError;
        if (!watchdogStop(&stopError)) {
            if (error) {
                *error = QString("已有看门狗无法安全停止：%1").arg(stopError);
            }
            return false;
        }
    }

    unsigned char currentCounter = 0;
    if (d->io->openWatchdog(&d->ioHandle, &currentCounter) != 0) {
        if (error) {
            *error = "打开 Windows 看门狗失败";
        }
        return false;
    }
    if (d->io->modWatchdog(&d->ioHandle, timerMode,
                           static_cast<unsigned char>(counter)) != 0) {
        d->io->closeWatchdog(&d->ioHandle);
        if (error) {
            *error = "设置 Windows 看门狗时间失败";
        }
        return false;
    }

    d->watchdogOpen = true;
    if (actualSeconds) {
        *actualSeconds = timerMode == VendorTimerSeconds ? counter : counter * 60;
    }
    return true;
}

bool Z39Device::watchdogKeepAlive(QString *error)
{
    if (!isOpen() || !d->watchdogOpen) {
        if (error) {
            *error = "看门狗尚未启动";
        }
        return false;
    }
    if (d->io->keepAlive(&d->ioHandle) != 0) {
        if (error) {
            *error = "Windows 喂狗失败";
        }
        return false;
    }
    return true;
}

bool Z39Device::watchdogStop(QString *error)
{
    if (!d->watchdogOpen) {
        return true;
    }
    d->watchdogOpen = false;
    if (d->io->closeWatchdog(&d->ioHandle) != 0) {
        if (error) {
            *error = "关闭 Windows 看门狗失败";
        }
        return false;
    }
    return true;
}
