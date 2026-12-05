#ifndef Z39_GPIO_H
#define Z39_GPIO_H

#include <QString>

class Z39Gpio
{
public:
    static constexpr int OutputCount = 8;
    static constexpr int InputCount = 8;

    Z39Gpio();
    ~Z39Gpio();

    Z39Gpio(const Z39Gpio &) = delete;
    Z39Gpio &operator=(const Z39Gpio &) = delete;

    bool open(QString *error = nullptr);
    void close();
    bool isOpen() const;

    bool setOutput(int channel, bool high, QString *error = nullptr);
    bool readPin(int pinIndex, bool *high, QString *error = nullptr) const;

    static int outputPin(int channel);
    static int inputPin(int channel);

private:
    int fd = -1;
};

#endif // Z39_GPIO_H
