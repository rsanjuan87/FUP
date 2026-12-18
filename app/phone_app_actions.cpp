#include "phone_app_actions.h"

#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <memory>

namespace {

constexpr int kTimeoutMs = 60 * 1000;
// Some phones accept "pm clear --cache-only" and never answer: do not keep the user waiting.
constexpr int kCacheTimeoutMs = 20 * 1000;

QString lastLine(const QString &output)
{
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (int i = lines.size() - 1; i >= 0; --i) {
        const QString line = lines.at(i).trimmed();
        if (!line.isEmpty())
            return line.left(300);
    }
    return QString();
}

QString failureCode(const QString &output)
{
    static const QRegularExpression code(QStringLiteral("(DELETE_FAILED_[A-Z_]+|Failure \\[([^\\]]+)\\])"));
    const QRegularExpressionMatch m = code.match(output);
    if (!m.hasMatch())
        return QString();
    return m.captured(2).isEmpty() ? m.captured(1) : m.captured(2);
}

} // namespace

PhoneAppActions::PhoneAppActions(QObject *parent) : QObject(parent)
{
    qRegisterMetaType<PhoneAppActions::Result>();
}

bool PhoneAppActions::parseAction(const QString &name, Action *action)
{
    if (name == QLatin1String("force_stop"))
        *action = Action::ForceStop;
    else if (name == QLatin1String("clear_cache"))
        *action = Action::ClearCache;
    else if (name == QLatin1String("clear_data"))
        *action = Action::ClearData;
    else if (name == QLatin1String("uninstall"))
        *action = Action::Uninstall;
    else
        return false;
    return true;
}

bool PhoneAppActions::isValidPackage(const QString &package)
{
    static const QRegularExpression pattern(QRegularExpression::anchoredPattern(
        QStringLiteral("[A-Za-z][A-Za-z0-9_]*(\\.[A-Za-z0-9_]+)+")));
    return package.size() <= 255 && pattern.match(package).hasMatch();
}

void PhoneAppActions::run(const QString &adbPath, const QString &serial, Action action, const QString &package)
{
    Result base;
    base.action = action;
    base.package = package;
    if (!isValidPackage(package)) {
        Result r = base;
        r.error = tr("That is not a valid app.", "app.err.invalid");
        r.errorCode = QStringLiteral("invalid");
        emit finished(r);
        return;
    }

    QStringList args = {QStringLiteral("-s"), serial, QStringLiteral("shell")};
    switch (action) {
    case Action::ForceStop:  args << QStringLiteral("am") << QStringLiteral("force-stop") << package; break;
    case Action::ClearCache: args << QStringLiteral("pm") << QStringLiteral("clear") << QStringLiteral("--cache-only") << package; break;
    case Action::ClearData:  args << QStringLiteral("pm") << QStringLiteral("clear") << package; break;
    case Action::Uninstall:  args << QStringLiteral("pm") << QStringLiteral("uninstall") << package; break;
    }

    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    auto done = std::make_shared<bool>(false);
    auto finish = [this, process, done](const Result &result) {
        if (*done)
            return;
        *done = true;
        process->deleteLater();
        emit finished(result);
    };
    connect(process, &QProcess::errorOccurred, this, [base, finish](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        Result r = base;
        r.error = tr("adb could not start.", "apk.err.adb");
        r.errorCode = QStringLiteral("adb");
        finish(r);
    });
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [base, process, finish](int code, QProcess::ExitStatus status) {
        const QString output = QString::fromUtf8(process->readAll());
        Result r = base;
        // am force-stop prints nothing; pm prints "Success" or an error.
        const bool pm = base.action != Action::ForceStop;
        r.ok = status == QProcess::NormalExit && code == 0
               && (!pm || output.contains(QLatin1String("Success")));
        if (!r.ok) {
            r.errorCode = failureCode(output);
            const QString detail = lastLine(output);
            if (base.action == Action::ClearCache
                && (output.contains(QLatin1String("Unknown option")) || output.contains(QLatin1String("cache-only"))
                    || output.contains(QLatin1String("Exception")) || r.errorCode.isEmpty())) {
                r.errorCode = QStringLiteral("unsupported");
                r.error = tr("This Android version cannot clear the cache of a single app. Use \"Clear data\" or the app settings of the phone.", "app.err.cache");
            } else if (r.errorCode == QLatin1String("DELETE_FAILED_INTERNAL_ERROR")
                       || r.errorCode == QLatin1String("DELETE_FAILED_DEVICE_POLICY_MANAGER")) {
                r.error = tr("The phone does not let this app be uninstalled (it is a system app or is protected).", "app.err.protected");
            } else if (r.errorCode == QLatin1String("DELETE_FAILED_USER_RESTRICTED")) {
                r.error = tr("The phone is restricted from uninstalling apps.", "app.err.restricted");
            } else {
                r.error = detail.isEmpty() ? tr("The phone could not do it.", "app.err.generic")
                                           : tr("The phone could not do it: %1", "app.err.generic_detail").arg(detail);
            }
        }
        finish(r);
    });
    process->start(adbPath, args);
    QTimer::singleShot(action == Action::ClearCache ? kCacheTimeoutMs : kTimeoutMs, process,
                       [base, process, finish]() {
        if (process->state() == QProcess::NotRunning)
            return;
        process->kill();
        Result r = base;
        if (base.action == Action::ClearCache) {
            r.errorCode = QStringLiteral("unsupported");
            r.error = tr("This Android version cannot clear the cache of a single app. Use \"Clear data\" or the app settings of the phone.", "app.err.cache");
        } else {
            r.errorCode = QStringLiteral("timeout");
            r.error = tr("The phone took too long and the action was stopped.", "app.err.timeout");
        }
        finish(r);
    });
}
