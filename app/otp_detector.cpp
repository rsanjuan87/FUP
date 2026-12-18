#include "otp_detector.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVector>

namespace {
struct Candidate {
    QString code;
    int start = 0;
    int end = 0;
    int score = 0;
    bool nearbyCredentialCue = false;
    bool nearbySpecificCue = false;
};

constexpr int kNoCue = 1 << 20;
constexpr qint64 kMaxRulesBytes = 256 * 1024;

/// Characters between the candidate and the nearest cue match (0 when they touch); kNoCue if none.
int cueDistance(const QRegularExpression &pattern, const QString &text, int start, int end)
{
    int best = kNoCue;
    QRegularExpressionMatchIterator matches = pattern.globalMatch(text);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        const int gap = match.capturedEnd() <= start ? start - match.capturedEnd()
                        : (match.capturedStart() >= end ? match.capturedStart() - end : 0);
        best = qMin(best, gap);
    }
    return best;
}

QString normalizedCode(const QString &candidate)
{
    QString code = candidate;
    code.remove(QLatin1Char(' '));
    code.remove(QLatin1Char('-'));
    return code;
}

QVector<Candidate> findCandidates(const OtpRules &rules, const QString &text)
{
    QVector<Candidate> candidates;
    auto collect = [&](const QRegularExpression &pattern, bool numeric) {
        QRegularExpressionMatchIterator matches = pattern.globalMatch(text);
        while (matches.hasNext()) {
            const QRegularExpressionMatch match = matches.next();
            const QString raw = match.captured();
            const QString code = normalizedCode(raw);
            if (numeric && (code.size() < rules.minDigits || code.size() > rules.maxDigits
                            || rules.dateLike.match(raw).hasMatch()))
                continue;
            if (!numeric && (code.size() < rules.minAlnum || code.size() > rules.maxAlnum))
                continue;

            bool hasDigit = false;
            bool hasLetter = false;
            for (const QChar character : code) {
                hasDigit = hasDigit || character.isDigit();
                hasLetter = hasLetter || character.isLetter();
            }
            if (!hasDigit || (!numeric && !hasLetter))
                continue;

            Candidate candidate;
            candidate.code = code;
            candidate.start = match.capturedStart();
            candidate.end = match.capturedEnd();
            const int credentialDistance = cueDistance(rules.credentialCue, text, candidate.start, candidate.end);
            const int specificDistance = cueDistance(rules.specificCue, text, candidate.start, candidate.end);
            const int negativeDistance = cueDistance(rules.negativeCue, text, candidate.start, candidate.end);
            // A cue that names the code right next to it ("OTP is 123456", "code: 123456") wins
            // over a distant "order"/"transaction"; the nearest cue decides.
            if (negativeDistance <= rules.cueDistance
                    && negativeDistance <= qMin(credentialDistance, specificDistance))
                continue;
            candidate.nearbyCredentialCue = credentialDistance <= rules.cueDistance;
            candidate.nearbySpecificCue = specificDistance <= rules.cueDistance
                                          || credentialDistance <= rules.adjacentCredentialDistance;
            candidate.score = numeric ? 1 : 2;
            candidate.score += candidate.nearbyCredentialCue ? 4 : 0;
            candidate.score += candidate.nearbySpecificCue ? 8 : 0;

            bool duplicate = false;
            for (Candidate &existing : candidates) {
                if (existing.code == candidate.code) {
                    duplicate = true;
                    if (candidate.score > existing.score)
                        existing = candidate;
                    break;
                }
            }
            if (!duplicate)
                candidates.append(candidate);
        }
    };

    collect(rules.numeric, true);
    const int numericCount = candidates.size();
    collect(rules.alphanumeric, false);
    // "G-553821": a short letter prefix in front of a numeric code is a label, not part of the code.
    for (int i = candidates.size() - 1; i >= numericCount; --i) {
        int letters = 0;
        for (const QChar character : candidates.at(i).code)
            letters += character.isLetter() ? 1 : 0;
        if (letters > 1)
            continue;
        for (int j = 0; j < numericCount; ++j) {
            if (candidates.at(j).start < candidates.at(i).end && candidates.at(i).start < candidates.at(j).end) {
                candidates.removeAt(i);
                break;
            }
        }
    }
    return candidates;
}

bool compile(const QJsonObject &patterns, const char *name, QRegularExpression *out,
             QRegularExpression::PatternOptions options, QString *error)
{
    const QString source = patterns.value(QLatin1String(name)).toString();
    if (source.isEmpty() || source.size() > 8192) {
        if (error != nullptr)
            *error = QStringLiteral("pattern %1 is missing or too long").arg(QLatin1String(name));
        return false;
    }
    QRegularExpression regex(source, options | QRegularExpression::UseUnicodePropertiesOption);
    if (!regex.isValid()) {
        if (error != nullptr)
            *error = QStringLiteral("pattern %1 does not compile: %2").arg(QLatin1String(name), regex.errorString());
        return false;
    }
    *out = regex;
    return true;
}

OtpRules g_active;
bool g_activeSet = false;
} // namespace

bool OtpRules::parse(const QByteArray &json, OtpRules *out, QString *error)
{
    auto fail = [error](const QString &why) {
        if (error != nullptr)
            *error = why;
        return false;
    };
    if (json.isEmpty() || json.size() > kMaxRulesBytes)
        return fail(QStringLiteral("rules file has an unusable size"));
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
        return fail(QStringLiteral("rules file is not a JSON object"));
    const QJsonObject root = document.object();
    if (root.value("schema").toInt() != 1)
        return fail(QStringLiteral("unsupported rules schema"));
    OtpRules rules;
    rules.version = root.value("version").toInt();
    if (rules.version <= 0)
        return fail(QStringLiteral("rules version is missing"));
    const QJsonObject patterns = root.value("patterns").toObject();
    const QRegularExpression::PatternOptions ci = QRegularExpression::CaseInsensitiveOption;
    QString problem;
    if (!compile(patterns, "numeric", &rules.numeric, {}, &problem)
            || !compile(patterns, "alphanumeric", &rules.alphanumeric, {}, &problem)
            || !compile(patterns, "credentialCue", &rules.credentialCue, ci, &problem)
            || !compile(patterns, "specificCue", &rules.specificCue, ci, &problem)
            || !compile(patterns, "negativeCue", &rules.negativeCue, ci, &problem)
            || !compile(patterns, "dateLike", &rules.dateLike, {}, &problem))
        return fail(problem);
    const QJsonObject params = root.value("params").toObject();
    auto number = [&params](const char *name, int fallback, int low, int high, bool *ok) {
        const int value = params.contains(QLatin1String(name)) ? params.value(QLatin1String(name)).toInt(-1) : fallback;
        if (value < low || value > high)
            *ok = false;
        return value;
    };
    bool ok = true;
    rules.minDigits = number("minDigits", 4, 3, 10, &ok);
    rules.maxDigits = number("maxDigits", 8, 4, 12, &ok);
    rules.minAlnum = number("minAlnum", 4, 3, 10, &ok);
    rules.maxAlnum = number("maxAlnum", 12, 4, 16, &ok);
    rules.cueDistance = number("cueDistance", 40, 0, 200, &ok);
    rules.adjacentCredentialDistance = number("adjacentCredentialDistance", 25, 0, 200, &ok);
    if (!ok || rules.minDigits > rules.maxDigits || rules.minAlnum > rules.maxAlnum)
        return fail(QStringLiteral("rules parameters are out of range"));
    for (const QJsonValue &mode : root.value("autoCopy").toArray()) {
        if (mode.toString() == QLatin1String("medium"))
            rules.autoCopyMedium = true;
        else if (mode.toString() != QLatin1String("high"))
            return fail(QStringLiteral("unknown autoCopy mode"));
    }
    rules.tests = root.value("tests").toArray();
    *out = rules;
    return true;
}

bool OtpRules::copies(OtpConfidence confidence) const
{
    return confidence == OtpConfidence::High || (autoCopyMedium && confidence == OtpConfidence::Medium);
}

bool OtpRules::passes(const QJsonArray &cases, QString *failure) const
{
    for (const QJsonValue &value : cases) {
        const QJsonObject test = value.toObject();
        const QString title = test.value("title").toString();
        const QString body = test.value("body").toString();
        const QString expected = test.value("copy").toString();
        const OtpResult result = OtpDetector::detect(*this, title, body);
        const QString copied = copies(result.confidence) ? result.code : QString();
        if (copied != expected) {
            if (failure != nullptr)
                *failure = QStringLiteral("\"%1\": expected \"%2\", got \"%3\"").arg(body, expected, copied);
            return false;
        }
    }
    return true;
}

OtpResult OtpDetector::detect(const QString &title, const QString &body)
{
    return detect(activeRules(), title, body);
}

OtpResult OtpDetector::detect(const OtpRules &rules, const QString &title, const QString &body)
{
    const QString text = title + QLatin1Char('\n') + body;
    QVector<Candidate> candidates = findCandidates(rules, text);
    if (candidates.isEmpty())
        return {};

    int bestIndex = 0;
    for (int i = 1; i < candidates.size(); ++i) {
        if (candidates.at(i).score > candidates.at(bestIndex).score)
            bestIndex = i;
    }

    OtpResult result;
    result.code = candidates.at(bestIndex).code;
    if (candidates.size() > 1) {
        result.confidence = OtpConfidence::Multiple;
    } else {
        const Candidate &candidate = candidates.first();
        if (candidate.nearbySpecificCue)
            result.confidence = OtpConfidence::High;
        else if (candidate.nearbyCredentialCue)
            result.confidence = OtpConfidence::Medium;
        else
            result.confidence = OtpConfidence::Low;
    }
    return result;
}

bool OtpDetector::shouldAutoCopy(OtpConfidence confidence)
{
    return activeRules().copies(confidence);
}

const OtpRules &OtpDetector::bundledRules()
{
    static const OtpRules rules = [] {
        OtpRules parsed;
        QFile file(QStringLiteral(":/otp_rules.json"));
        QString error;
        if (!file.open(QIODevice::ReadOnly) || !OtpRules::parse(file.readAll(), &parsed, &error))
            qWarning("bundled OTP rules unavailable: %s", qPrintable(error));
        return parsed;
    }();
    return rules;
}

const OtpRules &OtpDetector::activeRules()
{
    if (!g_activeSet) {
        g_active = bundledRules();
        g_activeSet = true;
    }
    return g_active;
}

void OtpDetector::setActiveRules(const OtpRules &rules)
{
    g_active = rules;
    g_activeSet = true;
}
