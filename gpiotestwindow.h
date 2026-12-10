#ifndef GPIOTESTWINDOW_H
#define GPIOTESTWINDOW_H

#include <QWidget>

#include "z39_device.h"

class QLabel;
class QLineEdit;
class QPushButton;
class QTimer;

class GpioTestWindow : public QWidget
{
    Q_OBJECT

public:
    explicit GpioTestWindow(QWidget *parent = nullptr);
    ~GpioTestWindow() override;

private slots:
    void onOutButtonClicked();
    void updateInputs();
    void onWatchdogStartClicked();
    void onWatchdogFeedClicked();
    void onWatchdogStopClicked();

private:
    void setupUi();
    void refreshOutputs();
    void updateOutputButton(int channel, bool value);
    void showStatus(const QString &msg, bool isError = false);

    QPushButton *btnOut[Z39Device::OutputCount] = {};
    QLabel *lblIn[Z39Device::InputCount] = {};
    QLabel *statusLabel = nullptr;
    QPushButton *btnWatchdogStart = nullptr;
    QPushButton *btnWatchdogFeed = nullptr;
    QPushButton *btnWatchdogStop = nullptr;
    QLineEdit *timeoutEdit = nullptr;
    QTimer *pollTimer = nullptr;

    Z39Device device;
    bool gpioOpenErrorShown = false;
};

#endif // GPIOTESTWINDOW_H
