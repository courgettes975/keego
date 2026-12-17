// KEEGO iOS: unlock with Face ID / Touch ID (see Biometrics.h).

#include "Biometrics.h"

#include <QCryptographicHash>

#import <Foundation/Foundation.h>
#import <LocalAuthentication/LocalAuthentication.h>
#import <Security/Security.h>

namespace
{
    NSString* const kService = @"com.keego.mobile.biometric-unlock";
    QString g_accessGroup;

    NSDictionary* baseQuery(const QString& itemId)
    {
        return @{
            (__bridge id)kSecClass : (__bridge id)kSecClassGenericPassword,
            (__bridge id)kSecAttrService : kService,
            (__bridge id)kSecAttrAccount : itemId.toNSString(),
        };
    }

    QString describe(OSStatus status)
    {
        switch (status) {
        case errSecUserCanceled:
            return QStringLiteral("cancelled");
        case errSecAuthFailed:
            return QStringLiteral("not recognized");
        case errSecItemNotFound:
            return QStringLiteral("nothing stored");
        default:
            return QStringLiteral("Keychain error %1").arg(int(status));
        }
    }
} // namespace

QString Biometrics::idForName(const QString& databaseName)
{
    if (databaseName.isEmpty()) {
        return QString();
    }
    return QString::fromLatin1(QCryptographicHash::hash(databaseName.toUtf8(), QCryptographicHash::Sha256).toHex().left(32));
}

void Biometrics::setAccessGroup(const QString& group)
{
    g_accessGroup = group;
}

bool Biometrics::available()
{
    LAContext* context = [[LAContext alloc] init];
    NSError* error = nil;
    return [context canEvaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics error:&error];
}

QString Biometrics::kindName()
{
    LAContext* context = [[LAContext alloc] init];
    NSError* error = nil;
    [context canEvaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics error:&error];
    return context.biometryType == LABiometryTypeTouchID ? QStringLiteral("Touch ID") : QStringLiteral("Face ID");
}

bool Biometrics::hasSecret(const QString& itemId)
{
    // no prompt: only asks whether the item exists
    LAContext* context = [[LAContext alloc] init];
    context.interactionNotAllowed = YES;
    NSMutableDictionary* query = [baseQuery(itemId) mutableCopy];
    query[(__bridge id)kSecUseAuthenticationContext] = context;
    query[(__bridge id)kSecReturnAttributes] = @YES;
    OSStatus status = SecItemCopyMatching((__bridge CFDictionaryRef)query, nullptr);
    return status == errSecSuccess || status == errSecInteractionNotAllowed;
}

bool Biometrics::storeSecret(const QString& itemId, const QString& secret, QString* error)
{
    removeSecret(itemId);
    CFErrorRef cfError = nullptr;
    SecAccessControlRef access = SecAccessControlCreateWithFlags(
        kCFAllocatorDefault, kSecAttrAccessibleWhenPasscodeSetThisDeviceOnly, kSecAccessControlBiometryCurrentSet, &cfError);
    if (!access) {
        if (error) {
            *error = QStringLiteral("cannot create the access control");
        }
        if (cfError) {
            CFRelease(cfError);
        }
        return false;
    }
    NSMutableDictionary* item = [baseQuery(itemId) mutableCopy];
    item[(__bridge id)kSecValueData] = [secret.toNSString() dataUsingEncoding:NSUTF8StringEncoding];
    item[(__bridge id)kSecAttrAccessControl] = (__bridge id)access;
    if (!g_accessGroup.isEmpty()) {
        item[(__bridge id)kSecAttrAccessGroup] = g_accessGroup.toNSString(); // shared with the AutoFill extension
    }
    OSStatus status = SecItemAdd((__bridge CFDictionaryRef)item, nullptr);
    CFRelease(access);
    if (status != errSecSuccess) {
        if (error) {
            *error = describe(status);
        }
        return false;
    }
    return true;
}

void Biometrics::removeSecret(const QString& itemId)
{
    SecItemDelete((__bridge CFDictionaryRef)baseQuery(itemId));
}

void Biometrics::readSecret(const QString& itemId, const QString& reason,
                            std::function<void(bool, const QString&, const QString&)> done)
{
    NSDictionary* base = baseQuery(itemId);
    NSString* nsReason = reason.toNSString();
    std::function<void(bool, const QString&, const QString&)> callback = done;
    // the Keychain call blocks while Face ID is shown: not on the interface thread
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        LAContext* context = [[LAContext alloc] init];
        context.localizedReason = nsReason;
        NSMutableDictionary* query = [base mutableCopy];
        query[(__bridge id)kSecReturnData] = @YES;
        query[(__bridge id)kSecUseAuthenticationContext] = context;
        CFTypeRef result = nullptr;
        OSStatus status = SecItemCopyMatching((__bridge CFDictionaryRef)query, &result);
        QString secret;
        if (status == errSecSuccess && result) {
            NSData* data = (__bridge_transfer NSData*)result;
            secret = QString::fromUtf8(reinterpret_cast<const char*>(data.bytes), int(data.length));
        }
        const QString problem = status == errSecSuccess ? QString() : describe(status);
        dispatch_async(dispatch_get_main_queue(), ^{
            callback(status == errSecSuccess, secret, problem);
        });
    });
}
