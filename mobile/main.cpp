#include "appcontroller.h"

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QLockFile>
#include <QQmlApplicationEngine>
#include <QStandardPaths>
#include <QQuickStyle>
#include <QTimer>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("Harbor Mobile");
    QQuickStyle::setStyle("Basic");

    QCommandLineParser parser;
    parser.setApplicationDescription("Harbor Mobile Slice 2A development client");
    parser.addHelpOption();
    const QCommandLineOption profileOption("dev-profile", "Select slice0b, slice2a or slice2a-locked.", "name");
    const QCommandLineOption helperOption("helper", "Absolute path to the built Harbor helper.", "path");
    parser.addOptions({profileOption, helperOption});
    parser.process(app);
    const auto helper = parser.value(helperOption);
    const auto name = parser.value(profileOption);
    if (!parser.positionalArguments().isEmpty() || parser.values(profileOption).size() != 1
        || (name != "slice0b" && name != "slice2a" && name != "slice2a-locked")
        || !QDir::isAbsolutePath(helper)) {
        qCritical("Specify a supported --dev-profile and --helper with an absolute path.");
        return 2;
    }

    // Serialize mobile profiles in the launcher session. CLI registration
    // and helper ownership still use the selected profile's private runtime.
    const auto runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    QLockFile active(runtime + "/harbor-mobile.lock");
    active.setStaleLockTime(0);
    if (runtime.isEmpty() || !active.tryLock()) {
        qCritical("Cannot open another mobile profile. Check the launcher session.");
        return 2;
    }

    // Keep the GUI's launcher Wayland environment. Only the helper receives the
    // disposable runtime directory, which is shared with the phone CLI profile.
    const auto base = QDir::homePath() + "/.local/share/harbor-mobile-" + name;
    AppController controller({base + "/home", base + "/state", base + "/runtime", helper, name != "slice0b"});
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
