#ifndef OTP_DETECTOR_H
#define OTP_DETECTOR_H

#include <QString>
#include <QStringList>

enum class OtpConfidence { Low, Medium, High, Multiple };

struct OtpResult {
    OtpConfidence confidence = OtpConfidence::Low;
    QString code;
};

class OtpDetector
{
public:
    static OtpResult detect(const QString &title, const QString &body);
};

#endif
