#include "gpiotestwindow.h"
#include <QApplication>
#include <QFontDatabase>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);

    // Z39 工控镜像不一定安装中文字体，随程序加载字体以避免界面乱码。
    const int fontId = QFontDatabase::addApplicationFont(":/fonts/DroidSansFallback.ttf");
    QFont font = a.font();
    if (fontId >= 0) {
        const QStringList families = QFontDatabase::applicationFontFamilies(fontId);
        if (!families.isEmpty()) {
            font.setFamily(families.first());
        }
    }
    font.setPointSize(10);
    a.setFont(font);

    GpioTestWindow w;
    w.show();
    return a.exec();
}
