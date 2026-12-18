// Usage: otp_rules_check [rules.json]
// Without an argument it checks app/otp_rules.json (the file compiled into the app).
// Exit code 0: the file parses, and passes its own cases and the built-in ones.
#include "../../app/otp_detector.h"

#include <QCoreApplication>
#include <QFile>
#include <QTextStream>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    QTextStream err(stderr);

    const OtpRules &bundled = OtpDetector::bundledRules();
    if (bundled.version <= 0) {
        err << "the built-in rules did not load\n";
        return 2;
    }
    OtpRules rules = bundled;
    QString name = QStringLiteral("built-in rules");
    if (argc > 1) {
        name = QString::fromLocal8Bit(argv[1]);
        QFile file(name);
        QString error;
        if (!file.open(QIODevice::ReadOnly)) {
            err << "cannot read " << name << "\n";
            return 2;
        }
        if (!OtpRules::parse(file.read(300 * 1024), &rules, &error)) {
            err << name << ": " << error << "\n";
            return 1;
        }
    }
    QString failure;
    if (!rules.passes(rules.tests, &failure)) {
        err << name << ": its own test failed: " << failure << "\n";
        return 1;
    }
    if (!rules.passes(bundled.tests, &failure)) {
        err << name << ": a built-in test failed: " << failure << "\n";
        return 1;
    }
    out << name << ": version " << rules.version << ", " << rules.tests.size() << " own cases and "
        << bundled.tests.size() << " built-in cases pass\n";
    return 0;
}
