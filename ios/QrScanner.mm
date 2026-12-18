// KEEGO iOS: scan a QR code with the camera or from a photo (see QrScanner.h).

#include "QrScanner.h"

#include <QWidget>

#import <AVFoundation/AVFoundation.h>
#import <CoreImage/CoreImage.h>
#import <PhotosUI/PhotosUI.h>
#import <UIKit/UIKit.h>

typedef void (^KeegoScanDone)(NSString* text, NSString* error);

namespace
{
    NSString* decodeImage(UIImage* image)
    {
        CIImage* ci = image.CIImage ?: (image.CGImage ? [[CIImage alloc] initWithCGImage:image.CGImage] : nil);
        if (!ci) {
            return nil;
        }
        CIDetector* detector = [CIDetector detectorOfType:CIDetectorTypeQRCode
                                                  context:nil
                                                  options:@{CIDetectorAccuracy : CIDetectorAccuracyHigh}];
        for (CIFeature* feature in [detector featuresInImage:ci]) {
            if ([feature isKindOfClass:[CIQRCodeFeature class]]) {
                NSString* text = ((CIQRCodeFeature*)feature).messageString;
                if (text.length) {
                    return text;
                }
            }
        }
        return nil;
    }

    UIViewController* topController(QWidget* parent)
    {
        UIView* view = (__bridge UIView*)reinterpret_cast<void*>(parent->window()->winId());
        UIViewController* top = view.window.rootViewController;
        while (top.presentedViewController) {
            top = top.presentedViewController;
        }
        return top;
    }
} // namespace

// ------------------------------------------------------------------------------------------ camera

@interface KeegoScanController : UIViewController <AVCaptureMetadataOutputObjectsDelegate>
@property(nonatomic, copy) KeegoScanDone finished;
@end

@implementation KeegoScanController {
    AVCaptureSession* _session;
    AVCaptureVideoPreviewLayer* _preview;
    BOOL _done;
}

- (void)viewDidLoad
{
    [super viewDidLoad];
    self.view.backgroundColor = UIColor.blackColor;

    UIButton* cancel = [UIButton buttonWithType:UIButtonTypeSystem];
    [cancel setTitle:NSLocalizedString(@"Cancel", nil) forState:UIControlStateNormal];
    cancel.tintColor = UIColor.whiteColor;
    cancel.titleLabel.font = [UIFont preferredFontForTextStyle:UIFontTextStyleBody];
    [cancel addTarget:self action:@selector(cancel) forControlEvents:UIControlEventTouchUpInside];
    cancel.translatesAutoresizingMaskIntoConstraints = NO;

    UILabel* hint = [[UILabel alloc] init];
    hint.text = NSLocalizedString(@"Point the camera at the QR code of the one-time code", nil);
    hint.textColor = UIColor.whiteColor;
    hint.numberOfLines = 0;
    hint.textAlignment = NSTextAlignmentCenter;
    hint.font = [UIFont preferredFontForTextStyle:UIFontTextStyleHeadline];
    hint.translatesAutoresizingMaskIntoConstraints = NO;

    // frame in the middle
    UIView* frame = [[UIView alloc] init];
    frame.layer.borderColor = UIColor.systemGreenColor.CGColor;
    frame.layer.borderWidth = 4;
    frame.layer.cornerRadius = 24;
    frame.translatesAutoresizingMaskIntoConstraints = NO;
    frame.userInteractionEnabled = NO;

    [self.view addSubview:frame];
    [self.view addSubview:hint];
    [self.view addSubview:cancel];
    UILayoutGuide* safe = self.view.safeAreaLayoutGuide;
    NSLayoutConstraint* width = [frame.widthAnchor constraintEqualToAnchor:self.view.widthAnchor multiplier:0.7];
    width.priority = UILayoutPriorityDefaultHigh;
    [NSLayoutConstraint activateConstraints:@[
        [cancel.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor constant:16],
        [cancel.topAnchor constraintEqualToAnchor:safe.topAnchor constant:8],
        [frame.centerXAnchor constraintEqualToAnchor:self.view.centerXAnchor],
        [frame.centerYAnchor constraintEqualToAnchor:self.view.centerYAnchor],
        width,
        [frame.widthAnchor constraintLessThanOrEqualToConstant:380],
        [frame.heightAnchor constraintEqualToAnchor:frame.widthAnchor],
        [hint.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor constant:24],
        [hint.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor constant:-24],
        [hint.bottomAnchor constraintEqualToAnchor:safe.bottomAnchor constant:-32],
    ]];
}

- (void)viewDidAppear:(BOOL)animated
{
    [super viewDidAppear:animated];
    switch ([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo]) {
    case AVAuthorizationStatusAuthorized:
        [self startCamera];
        break;
    case AVAuthorizationStatusNotDetermined: {
        __weak KeegoScanController* weakSelf = self;
        [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo
                                 completionHandler:^(BOOL granted) {
                                     dispatch_async(dispatch_get_main_queue(), ^{
                                         if (granted) {
                                             [weakSelf startCamera];
                                         } else {
                                             [weakSelf finishWithText:nil
                                                                error:NSLocalizedString(@"Camera access is off. Allow it for "
                                                                                        @"KEEGO in iOS Settings, or choose a "
                                                                                        @"photo instead.",
                                                                                        nil)];
                                         }
                                     });
                                 }];
        break;
    }
    default:
        [self finishWithText:nil
                       error:NSLocalizedString(@"Camera access is off. Allow it for KEEGO in iOS Settings, or choose a "
                                               @"photo instead.",
                                               nil)];
        break;
    }
}

- (void)startCamera
{
    AVCaptureDevice* device = [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeVideo];
    NSError* error = nil;
    AVCaptureDeviceInput* input = device ? [AVCaptureDeviceInput deviceInputWithDevice:device error:&error] : nil;
    if (!input) {
        [self finishWithText:nil error:NSLocalizedString(@"No camera is available. Choose a photo instead.", nil)];
        return;
    }
    _session = [[AVCaptureSession alloc] init];
    AVCaptureMetadataOutput* output = [[AVCaptureMetadataOutput alloc] init];
    if (![_session canAddInput:input] || ![_session canAddOutput:output]) {
        [self finishWithText:nil error:NSLocalizedString(@"The camera cannot be used.", nil)];
        return;
    }
    [_session addInput:input];
    [_session addOutput:output];
    [output setMetadataObjectsDelegate:self queue:dispatch_get_main_queue()];
    output.metadataObjectTypes = @[ AVMetadataObjectTypeQRCode ];

    _preview = [AVCaptureVideoPreviewLayer layerWithSession:_session];
    _preview.videoGravity = AVLayerVideoGravityResizeAspectFill;
    _preview.frame = self.view.bounds;
    [self.view.layer insertSublayer:_preview atIndex:0];
    [self updateOrientation];

    AVCaptureSession* session = _session;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        [session startRunning]; // blocks: not on the interface thread
    });
}

- (void)updateOrientation
{
    AVCaptureConnection* connection = _preview.connection;
    if (!connection) {
        return;
    }
    UIInterfaceOrientation orientation = self.view.window.windowScene.interfaceOrientation;
    if (@available(iOS 17.0, *)) {
        CGFloat angle = 90; // portrait
        switch (orientation) {
        case UIInterfaceOrientationLandscapeLeft: angle = 180; break;
        case UIInterfaceOrientationLandscapeRight: angle = 0; break;
        case UIInterfaceOrientationPortraitUpsideDown: angle = 270; break;
        default: angle = 90; break;
        }
        if ([connection isVideoRotationAngleSupported:angle]) {
            connection.videoRotationAngle = angle;
        }
    } else {
        AVCaptureVideoOrientation value = AVCaptureVideoOrientationPortrait;
        switch (orientation) {
        case UIInterfaceOrientationLandscapeLeft: value = AVCaptureVideoOrientationLandscapeLeft; break;
        case UIInterfaceOrientationLandscapeRight: value = AVCaptureVideoOrientationLandscapeRight; break;
        case UIInterfaceOrientationPortraitUpsideDown: value = AVCaptureVideoOrientationPortraitUpsideDown; break;
        default: break;
        }
        if (connection.isVideoOrientationSupported) {
            connection.videoOrientation = value;
        }
    }
}

- (void)viewDidLayoutSubviews
{
    [super viewDidLayoutSubviews];
    _preview.frame = self.view.bounds;
    [self updateOrientation];
}

- (void)captureOutput:(AVCaptureOutput*)output
    didOutputMetadataObjects:(NSArray<__kindof AVMetadataObject*>*)metadataObjects
              fromConnection:(AVCaptureConnection*)connection
{
    if (_done) {
        return;
    }
    for (AVMetadataObject* object in metadataObjects) {
        if ([object isKindOfClass:[AVMetadataMachineReadableCodeObject class]]) {
            NSString* text = ((AVMetadataMachineReadableCodeObject*)object).stringValue;
            if (text.length) {
                [[[UINotificationFeedbackGenerator alloc] init] notificationOccurred:UINotificationFeedbackTypeSuccess];
                [self finishWithText:text error:nil];
                return;
            }
        }
    }
}

- (void)cancel
{
    [self finishWithText:nil error:nil];
}

- (void)finishWithText:(NSString*)text error:(NSString*)error
{
    if (_done) {
        return;
    }
    _done = YES;
    AVCaptureSession* session = _session;
    _session = nil;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        [session stopRunning];
    });
    KeegoScanDone done = self.finished;
    [self dismissViewControllerAnimated:YES
                             completion:^{
                                 if (done) {
                                     done(text, error);
                                 }
                             }];
}

@end

// ------------------------------------------------------------------------------------------ photo

@interface KeegoPhotoDelegate : NSObject <PHPickerViewControllerDelegate>
@property(nonatomic, copy) KeegoScanDone finished;
@end

@implementation KeegoPhotoDelegate

- (void)picker:(PHPickerViewController*)picker didFinishPicking:(NSArray<PHPickerResult*>*)results
{
    KeegoScanDone done = self.finished;
    [picker dismissViewControllerAnimated:YES completion:nil];
    PHPickerResult* result = results.firstObject;
    if (!result) {
        done(nil, nil); // cancelled
        return;
    }
    [result.itemProvider loadObjectOfClass:[UIImage class]
                         completionHandler:^(__kindof id<NSItemProviderReading> object, NSError* error) {
                             NSString* text = [object isKindOfClass:[UIImage class]] ? decodeImage((UIImage*)object) : nil;
                             dispatch_async(dispatch_get_main_queue(), ^{
                                 if (text) {
                                     done(text, nil);
                                 } else {
                                     done(nil,
                                          object ? NSLocalizedString(@"No QR code found in this image.", nil)
                                                 : NSLocalizedString(@"This image cannot be read.", nil));
                                 }
                             });
                         }];
}

@end

namespace
{
    // the delegates are only referenced weakly by UIKit: keep them alive until they are done
    KeegoPhotoDelegate* g_photoDelegate = nil;
} // namespace

void QrScanner::scan(QWidget* parent, std::function<void(const QString&, const QString&)> done)
{
    UIViewController* top = topController(parent);
    if (!top) {
        done(QString(), QStringLiteral("Cannot show the scanner."));
        return;
    }
    std::function<void(const QString&, const QString&)> callback = done;
    KeegoScanDone finish = ^(NSString* text, NSString* error) {
        g_photoDelegate = nil;
        callback(text ? QString::fromNSString(text) : QString(), error ? QString::fromNSString(error) : QString());
    };

    UIAlertController* sheet = [UIAlertController alertControllerWithTitle:NSLocalizedString(@"Scan a QR code", nil)
                                                                   message:nil
                                                            preferredStyle:UIAlertControllerStyleActionSheet];
    [sheet addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"Scan with the camera", nil)
                                              style:UIAlertActionStyleDefault
                                            handler:^(UIAlertAction*) {
                                                KeegoScanController* controller = [[KeegoScanController alloc] init];
                                                controller.finished = finish;
                                                controller.modalPresentationStyle = UIModalPresentationFullScreen;
                                                [top presentViewController:controller animated:YES completion:nil];
                                            }]];
    [sheet addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"Choose a photo or a screenshot", nil)
                                              style:UIAlertActionStyleDefault
                                            handler:^(UIAlertAction*) {
                                                PHPickerConfiguration* config = [[PHPickerConfiguration alloc] init];
                                                config.filter = [PHPickerFilter imagesFilter];
                                                config.selectionLimit = 1;
                                                PHPickerViewController* picker =
                                                    [[PHPickerViewController alloc] initWithConfiguration:config];
                                                g_photoDelegate = [[KeegoPhotoDelegate alloc] init];
                                                g_photoDelegate.finished = finish;
                                                picker.delegate = g_photoDelegate;
                                                [top presentViewController:picker animated:YES completion:nil];
                                            }]];
    [sheet addAction:[UIAlertAction actionWithTitle:NSLocalizedString(@"Cancel", nil)
                                              style:UIAlertActionStyleCancel
                                            handler:^(UIAlertAction*) {
                                                finish(nil, nil);
                                            }]];
    // iPad: the sheet is a popover
    UIPopoverPresentationController* popover = sheet.popoverPresentationController;
    if (popover) {
        popover.sourceView = top.view;
        popover.sourceRect = CGRectMake(CGRectGetMidX(top.view.bounds), CGRectGetMidY(top.view.bounds), 1, 1);
        popover.permittedArrowDirections = 0;
    }
    [top presentViewController:sheet animated:YES completion:nil];
}

QString QrScanner::decodeImageFile(const QString& path)
{
    UIImage* image = [UIImage imageWithContentsOfFile:path.toNSString()];
    NSString* text = image ? decodeImage(image) : nil;
    return text ? QString::fromNSString(text) : QString();
}
