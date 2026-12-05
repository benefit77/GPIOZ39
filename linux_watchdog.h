#ifndef LINUX_WATCHDOG_H
#define LINUX_WATCHDOG_H

#include <QString>

class LinuxWatchdog
{
public:
    LinuxWatchdog() = default;
    ~LinuxWatchdog();

    LinuxWatchdog(const LinuxWatchdog &) = delete;
    LinuxWatchdog &operator=(const LinuxWatchdog &) = delete;

    bool start(int requestedSeconds, int *actualSeconds, QString *error = nullptr);
    bool keepAlive(QString *error = nullptr);
    bool stop(QString *error = nullptr);
    bool isRunning() const;

private:
    void closeDevice();

    int fd = -1;
};

#endif // LINUX_WATCHDOG_H
