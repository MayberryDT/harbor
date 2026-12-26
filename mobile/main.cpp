#include "appcontroller.h"

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QTimer>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("Harbor Mobile");
    QQuickStyle::setStyle("Basic");

    QCommandLineParser parser;
    parser.setApplicationDescription("Harbor Mobile Slice 1A development client");
    parser.addHelpOption();
    const QCommandLineOption profileOption("dev-profile", "Select the disposable slice0b profile.", "name");
    const QCommandLineOption helperOption("helper", "Absolute path to the built Harbor helper.", "path");
    parser.addOptions({profileOption, helperOption});
    parser.process(app);
    const auto helper = parser.value(helperOption);
    if (!parser.positionalArguments().isEmpty() || parser.value(profileOption) != "slice0b"
        || !QDir::isAbsolutePath(helper)) {
        qCritical("Specify --dev-profile slice0b and --helper with an absolute path.");
        return 2;
    }

    // Keep the GUI's launcher Wayland environment. Only the helper receives the
    // disposable runtime directory, which is shared with the phone CLI profile.
    const auto base = QDir::homePath() + "/.local/share/harbor-mobile-slice0b";
    AppController controller({base + "/home", base + "/state", base + "/runtime", helper});
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"controller", QVariant::fromValue(&controller)}});
    engine.loadFromModule("Harbor.Mobile", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    QTimer::singleShot(0, &controller, &AppController::connectHelper);
    return app.exec();
}
