// KEEGO iOS: link to the Apple Watch (see WatchSync.h).

#include "WatchSync.h"

#include <QCoreApplication>
#include <QObject>
#include <QSettings>

#import <Foundation/Foundation.h>
#import <WatchConnectivity/WatchConnectivity.h>

namespace
{
    std::function<void()> g_onChange;
}

@interface KeegoWatchDelegate : NSObject <WCSessionDelegate>
@end

@implementation KeegoWatchDelegate

- (void)notifyChange
{
    dispatch_async(dispatch_get_main_queue(), ^{
        if (g_onChange) {
            g_onChange();
        }
    });
}

- (void)session:(WCSession*)session activationDidCompleteWithState:(WCSessionActivationState)activationState
          error:(NSError*)error
{
    [self notifyChange];
}

- (void)sessionDidBecomeInactive:(WCSession*)session
{
    [self notifyChange];
}

- (void)sessionDidDeactivate:(WCSession*)session
{
    // another watch was selected: the session must be activated again
    [session activateSession];
    [self notifyChange];
}

- (void)sessionWatchStateDidChange:(WCSession*)session
{
    [self notifyChange];
}

@end

namespace
{
    KeegoWatchDelegate* delegateObject()
    {
        static KeegoWatchDelegate* object = [[KeegoWatchDelegate alloc] init];
        return object;
    }
}

namespace WatchSync
{
    void start(std::function<void()> onChange)
    {
        g_onChange = std::move(onChange);
#ifndef KEEGO_WATCH_CARD
        return; // this build has no Apple Watch feature (App Store build)
#endif
        if (![WCSession isSupported]) {
            return;
        }
        WCSession* session = [WCSession defaultSession];
        session.delegate = delegateObject();
        [session activateSession];
    }

    State state()
    {
        State s;
#ifndef KEEGO_WATCH_CARD
        return s; // not supported: the Settings card stays hidden
#endif
        if (![WCSession isSupported]) {
            return s;
        }
        s.supported = true;
        WCSession* session = [WCSession defaultSession];
        s.activated = session.activationState == WCSessionActivationStateActivated;
        s.paired = session.isPaired;
        s.installed = session.isWatchAppInstalled;
        return s;
    }

    bool push(const QByteArray& json, QString* error)
    {
        const State s = state();
        if (!s.supported || !s.activated || !s.paired || !s.installed) {
            if (error) {
                *error = describe(s);
            }
            return false;
        }
        NSData* payload = [NSData dataWithBytes:json.constData() length:NSUInteger(json.size())];
        NSDictionary* context = @{
            @"v" : @1,
            @"payload" : payload,
            @"sent" : @([[NSDate date] timeIntervalSince1970]),
        };
        NSError* failure = nil;
        const BOOL ok = [[WCSession defaultSession] updateApplicationContext:context error:&failure];
        if (!ok && error) {
            *error = QString::fromNSString(failure.localizedDescription ?: @"unknown error");
        }
        return ok;
    }

    bool enabled()
    {
        return QSettings().value(QStringLiteral("watch/enabled"), false).toBool();
    }

    void setEnabled(bool on)
    {
        QSettings().setValue(QStringLiteral("watch/enabled"), on);
    }

    QString describe(const State& s)
    {
        if (!s.supported) {
            return QObject::tr("Apple Watch is not available on this device.");
        }
        if (!s.activated) {
            return QObject::tr("Connecting to your Apple Watch...");
        }
        if (!s.paired) {
            return QObject::tr("No Apple Watch is paired with this iPhone.");
        }
        if (!s.installed) {
            return QObject::tr("KEEGO is not installed on your Apple Watch yet. Open the Watch app on this iPhone, "
                               "then My Watch, and install KEEGO.");
        }
        return QObject::tr("KEEGO is installed on your Apple Watch.");
    }
}
