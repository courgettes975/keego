// KEEGO iOS: reads what a one-time code QR code says.
//
// Accepted: otpauth://totp/... links (the standard QR code of every site and authenticator app) and the
// otpauth-migration://offline?data=... export of Google Authenticator (one or several accounts). Counter based
// codes (HOTP) are refused: KEEGO only does time based codes.
#pragma once

#include <QList>
#include <QString>

namespace OtpQr
{
    struct Account
    {
        QString uri; // otpauth://totp/... as KEEGO stores it
        QString issuer; // "GitHub"
        QString account; // "alice@example.org"
    };

    // Empty list and a reason in `error` when the text is not a usable one-time code
    QList<Account> parse(const QString& text, QString* error);
} // namespace OtpQr
