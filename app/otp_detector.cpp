#include "otp_detector.h"

#include <QRegularExpression>
#include <QVector>

namespace {
struct Candidate {
    QString code;
    int start = 0;
    int end = 0;
    int score = 0;
    bool nearbyCredentialCue = false;
    bool nearbySpecificCue = false;
    bool nearbyNegativeCue = false;
};

const QRegularExpression &numericCandidatePattern()
{
    static const QRegularExpression pattern(
        // 4-8 digits, optionally grouped (123 456, 123-456, 12 34). Not part of a longer number,
        // phone, amount (1500.50, $500), date (12/18/2026, 10:30) or percentage.
        QStringLiteral("(?<![\\p{L}\\p{N}])(?<![$€£¥])(?<!\\d[.,:/])(?<!\\d[ -])"
                       "(?:\\d(?:[ -]?\\d){3,7})"
                       "(?![\\p{L}\\p{N}])(?![.,:/]\\d)(?![ -]\\d)(?!\\s?%)"));
    return pattern;
}

const QRegularExpression &alphanumericCandidatePattern()
{
    static const QRegularExpression pattern(
        QStringLiteral("(?<![\\p{L}\\p{N}])(?=[A-Za-z0-9-]{4,12}(?![\\p{L}\\p{N}]))"
                       "(?=[A-Za-z0-9-]*[A-Za-z])(?=[A-Za-z0-9-]*\\d)"
                       "[A-Za-z0-9]+(?:-[A-Za-z0-9]+)*(?![\\p{L}\\p{N}])"));
    return pattern;
}

const QRegularExpression &credentialCuePattern()
{
    static const QRegularExpression pattern(
        QStringLiteral("\\b(?:\\w*code|\\w*kode|c[oó]digo|\\w*codice|clave|contrase[nñ]a|passwor[dt]|pin|tan)\\b"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

const QRegularExpression &specificCuePattern()
{
    // Words that name a one-time credential. Generic verbs (use, enter...) and "expires" are not
    // here: they sit next to years, room numbers and prices as often as next to codes.
    static const QRegularExpression pattern(
        QStringLiteral("\\b(?:otp|one[ -]?time|verification|verify|authentication|authenticate|"
                       "sign[ -]?in|login|log[ -]?in|security|passcode|pass code|pin|verificaci[oó]n|"
                       "autenticaci[oó]n|autenticacao|confirmaci[oó]n|confirma[cç][aã]o|"
                       "v[eé]rification|authentification|anmeldung|best[aä]tigung|"
                       "verifizierung|verifica|accesso|do not share|don'?t share|"
                       "no compartas|n[aã]o compartilhe|ne partagez pas|nicht teilen|"
                       "non condividere)\\b"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

const QRegularExpression &negativeCuePattern()
{
    static const QRegularExpression pattern(
        QStringLiteral("\\b(?:(?:zip|postal|area|country|promo|discount|coupon|gift|colou?r|dial|tracking)\\s+code|"
                       "c[oó]digo postal|order|reference|tracking|shipment|phone|call|invoice|transaction|"
                       "amount|date|pedido|referencia|seguimiento|env[ií]o|tel[eé]fono|llama|"
                       "factura|transacci[oó]n|importe|data|commande|r[eé]f[eé]rence|suivi|"
                       "t[eé]l[eé]phone|facture|montant|bestellung|referenz|sendung|rechnung|"
                       "betrag|ordine|riferimento|spedizione|fattura|importo|zip|postal|postcode|area|country|"
                       "dial|extension|room|flight|gate|seat|floor|apartment|apt|points|"
                       "prefijo|vuelo|puerta|habitaci[oó]n|piso|puntos)\\b"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

QString normalizedCode(const QString &candidate)
{
    QString code = candidate;
    code.remove(QLatin1Char(' '));
    code.remove(QLatin1Char('-'));
    return code;
}

constexpr int kNoCue = 1 << 20;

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

bool looksLikeDateOrPhone(const QString &raw)
{
    static const QRegularExpression date(QRegularExpression::anchoredPattern(
        QStringLiteral("(?:\\d{4}[ -]\\d{1,2}[ -]\\d{1,2}|\\d{1,2}[ -]\\d{1,2}[ -]\\d{2,4})")));
    return date.match(raw).hasMatch();
}

QVector<Candidate> findCandidates(const QString &text)
{
    QVector<Candidate> candidates;
    auto collect = [&candidates, &text](const QRegularExpression &pattern, bool numeric) {
        QRegularExpressionMatchIterator matches = pattern.globalMatch(text);
        while (matches.hasNext()) {
            const QRegularExpressionMatch match = matches.next();
            const QString raw = match.captured();
            const QString code = normalizedCode(raw);
            if (numeric && (code.size() < 4 || code.size() > 8 || looksLikeDateOrPhone(raw)))
                continue;
            if (!numeric && (code.size() < 4 || code.size() > 12))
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
            const int credentialDistance = cueDistance(credentialCuePattern(), text, candidate.start, candidate.end);
            const int specificDistance = cueDistance(specificCuePattern(), text, candidate.start, candidate.end);
            const int negativeDistance = cueDistance(negativeCuePattern(), text, candidate.start, candidate.end);
            // A cue that names the code right next to it ("OTP is 123456", "code: 123456") wins
            // over a distant "order"/"transaction"; the nearest cue decides.
            if (negativeDistance <= 40 && negativeDistance <= qMin(credentialDistance, specificDistance))
                continue;
            candidate.nearbyCredentialCue = credentialDistance <= 40;
            candidate.nearbySpecificCue = specificDistance <= 40 || credentialDistance <= 25;
            candidate.nearbyNegativeCue = false;
            candidate.score = numeric ? 1 : 2;
            candidate.score += candidate.nearbyCredentialCue ? 4 : 0;
            candidate.score += candidate.nearbySpecificCue ? 8 : 0;
            candidate.score -= candidate.nearbyNegativeCue ? 12 : 0;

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

    collect(numericCandidatePattern(), true);
    const int numericCount = candidates.size();
    collect(alphanumericCandidatePattern(), false);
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
} // namespace

OtpResult OtpDetector::detect(const QString &title, const QString &body)
{
    const QString text = title + QLatin1Char('\n') + body;
    QVector<Candidate> candidates = findCandidates(text);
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
        if (candidate.nearbyNegativeCue) {
            result.confidence = OtpConfidence::Low;
        } else if (candidate.nearbySpecificCue) {
            result.confidence = OtpConfidence::High;
        } else if (candidate.nearbyCredentialCue) {
            result.confidence = OtpConfidence::Medium;
        } else {
            result.confidence = OtpConfidence::Low;
        }
    }
    return result;
}
