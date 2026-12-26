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
    parser.setApplicationDescription("Harbor Mobile Slice 1C development client");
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
    QVariantMap properties{{"controller", QVariant::fromValue(&controller)}};
    const auto scale = qgetenv("HARBOR_MOBILE_TEXT_SCALE").toDouble();
    if (scale >= 1.0 && scale <= 1.4)
        properties.insert("textScale", scale);
    bool ok = false;
    const auto clearance = qEnvironmentVariableIntValue("HARBOR_MOBILE_KEYBOARD_CLEARANCE", &ok);
    if (ok && clearance >= 0 && clearance <= 112)
        properties.insert("keyboardClearance", clearance);
    engine.setInitialProperties(properties);
    engine.loadFromModule("Harbor.Mobile", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    QTimer::singleShot(0, &controller, &AppController::connectHelper);
    return app.exec();
}
