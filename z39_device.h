#ifndef Z39_DEVICE_H
#define Z39_DEVICE_H

#include <QString>

class Z39Device
{
public:
    static constexpr int OutputCount = 8;
    static constexpr int InputCount = 8;

    Z39Device();
    ~Z39Device();

    Z39Device(const Z39Device &) = delete;
    Z39Device &operator=(const Z39Device &) = delete;

    bool open(QString *error = nullptr);
    void close();
    bool isOpen() const;
    QString interfaceName() const;

    bool setOutput(int channel, bool high, QString *error = nullptr);
    bool readPin(int pinIndex, bool *high, QString *error = nullptr) const;

    bool watchdogStart(int requestedSeconds,
                       int *actualSeconds = nullptr,
                       QString *error = nullptr);
    bool watchdogKeepAlive(QString *error = nullptr);
    bool watchdogStop(QString *error = nullptr);

    static int outputPin(int channel) { return 70 + channel; }
    static int inputPin(int channel) { return 80 + channel; }

private:
    struct Private;
    Private *d = nullptr;
};

#endif // Z39_DEVICE_H
