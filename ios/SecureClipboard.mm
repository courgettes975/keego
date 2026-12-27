// KEEGO iOS: copy a secret to the clipboard with an expiry date. See SecureClipboard.h.
#import <UIKit/UIKit.h>

#include "SecureClipboard.h"

void SecureClipboard::copy(const QString& text, int expireSeconds)
{
    NSMutableDictionary* options = [NSMutableDictionary dictionary];
    options[UIPasteboardOptionLocalOnly] = @YES; // never sent to the user's other devices
    if (expireSeconds > 0) {
        options[UIPasteboardOptionExpirationDate] = [NSDate dateWithTimeIntervalSinceNow:expireSeconds];
    }
    // "public.utf8-plain-text" is what other apps read as the clipboard's text
    [[UIPasteboard generalPasteboard] setItems:@[ @{@"public.utf8-plain-text" : text.toNSString()} ] options:options];
}
