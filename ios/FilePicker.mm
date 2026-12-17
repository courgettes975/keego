// KEEGO iOS: Files picker in "copy" mode (see FilePicker.h).

#include "FilePicker.h"

#include <QWidget>

#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

@interface KeegoPickerDelegate : NSObject <UIDocumentPickerDelegate>
@property(nonatomic, copy) void (^finished)(NSString* path);
@property(nonatomic, copy) void (^finishedWithURL)(NSURL* url);
@end

@implementation KeegoPickerDelegate

- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls
{
    Q_UNUSED(controller);
    if (self.finishedWithURL) {
        self.finishedWithURL(urls.firstObject);
    } else if (self.finished) {
        self.finished(urls.firstObject.path);
    }
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller
{
    Q_UNUSED(controller);
    if (self.finishedWithURL) {
        self.finishedWithURL(nil);
    } else if (self.finished) {
        self.finished(nil);
    }
}

@end

namespace
{
    // iOS does not know the .kdbx extension: another installed app (or the file provider) may declare its own type
    // for it, which does not always conform to "public.data", and the file is then greyed out. All the types that
    // iOS links to our extensions on this device are listed explicitly. "public.item" is not used: it also covers
    // folders, and the picker then stops opening files on iPad.
    NSArray<UTType*>* pickableTypes()
    {
        NSMutableArray<UTType*>* types = [NSMutableArray arrayWithObject:UTTypeData];
        for (NSString* extension in @[ @"kdbx", @"kdb", @"keyx", @"key" ]) {
            for (UTType* type in [UTType typesWithTag:extension tagClass:UTTagClassFilenameExtension conformingToType:nil]) {
                if (![types containsObject:type] && ![type conformsToType:UTTypeDirectory]) {
                    [types addObject:type];
                }
            }
        }
        return types;
    }

    // the picker only keeps a weak reference to its delegate: keep it alive until the picker is done
    KeegoPickerDelegate* g_delegate = nil;
}

namespace
{
    // Some file providers refuse to hand over a copy ("copy" mode fails with Cocoa error 3328 and the picker stays
    // open). The file is therefore opened in place, and KEEGO copies it itself while the access granted by the
    // picker is open, through a coordinated read (the provider downloads the file first if needed).
    NSString* copyPickedFile(NSURL* url, NSString** errorText)
    {
        const BOOL scoped = [url startAccessingSecurityScopedResource];
        NSFileManager* files = [NSFileManager defaultManager];
        NSString* dir = [NSTemporaryDirectory()
            stringByAppendingPathComponent:[@"keego-import-" stringByAppendingString:[NSUUID UUID].UUIDString]];
        [files createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
        NSURL* target = [NSURL fileURLWithPath:[dir stringByAppendingPathComponent:url.lastPathComponent]];

        __block NSError* copyError = nil;
        NSError* coordinationError = nil;
        NSFileCoordinator* coordinator = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
        [coordinator coordinateReadingItemAtURL:url
                                        options:NSFileCoordinatorReadingWithoutChanges
                                          error:&coordinationError
                                     byAccessor:^(NSURL* readable) {
                                         NSError* error = nil;
                                         if (![files copyItemAtURL:readable toURL:target error:&error]) {
                                             copyError = error;
                                         }
                                     }];
        if (scoped) {
            [url stopAccessingSecurityScopedResource];
        }
        NSError* problem = coordinationError ? coordinationError : copyError;
        if (problem) {
            [files removeItemAtPath:dir error:nil];
            *errorText = problem.localizedDescription;
            return nil;
        }
        return target.path;
    }
} // namespace

void FilePicker::pick(QWidget* parent, std::function<void(const QString&, const QString&)> done)
{
    UIView* view = reinterpret_cast<UIView*>(parent->window()->winId());
    UIViewController* top = view.window.rootViewController;
    while (top.presentedViewController) {
        top = top.presentedViewController;
    }
    if (!top) {
        done(QString(), QString());
        return;
    }

    UIDocumentPickerViewController* picker =
        [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:pickableTypes() asCopy:NO];
    picker.allowsMultipleSelection = NO;

    g_delegate = [[KeegoPickerDelegate alloc] init];
    std::function<void(const QString&, const QString&)> callback = done;
    g_delegate.finishedWithURL = ^(NSURL* url) {
        g_delegate = nil;
        if (!url) {
            callback(QString(), QString()); // cancelled
            return;
        }
        // the coordinated read may wait for a download: not on the interface thread
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            NSString* errorText = nil;
            NSString* path = copyPickedFile(url, &errorText);
            dispatch_async(dispatch_get_main_queue(), ^{
                callback(path ? QString::fromNSString(path) : QString(),
                         errorText ? QString::fromNSString(errorText) : QString());
            });
        });
    };
    picker.delegate = g_delegate;

    [top presentViewController:picker animated:YES completion:nil];
}

void FilePicker::exportFile(QWidget* parent, const QString& path, std::function<void(bool)> done)
{
    UIView* view = reinterpret_cast<UIView*>(parent->window()->winId());
    UIViewController* top = view.window.rootViewController;
    while (top.presentedViewController) {
        top = top.presentedViewController;
    }
    if (!top) {
        done(false);
        return;
    }
    NSURL* url = [NSURL fileURLWithPath:path.toNSString()];
    UIDocumentPickerViewController* picker = [[UIDocumentPickerViewController alloc] initForExportingURLs:@[ url ]
                                                                                                asCopy:YES];
    g_delegate = [[KeegoPickerDelegate alloc] init];
    std::function<void(bool)> callback = done;
    g_delegate.finished = ^(NSString* picked) {
        g_delegate = nil;
        callback(picked != nil);
    };
    picker.delegate = g_delegate;
    [top presentViewController:picker animated:YES completion:nil];
}

void FilePicker::protectLocalFile(const QString& path)
{
    NSString* nsPath = path.toNSString();
    [[NSFileManager defaultManager] setAttributes:@{NSFileProtectionKey : NSFileProtectionComplete}
                                     ofItemAtPath:nsPath
                                            error:nil];
    NSURL* url = [NSURL fileURLWithPath:nsPath];
    [url setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];
}
