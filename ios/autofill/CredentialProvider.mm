// KEEGO iOS AutoFill extension: shows the entries of the shared database when iOS asks for a password.
//
// Flow: iOS opens this screen from the keyboard or the password field -> unlock (Face ID if enabled in the app,
// otherwise the password) -> the entries that match the website come first -> tapping one hands the user name and
// password to iOS. If the entry has a one-time code, it is also put on the clipboard for 60 seconds (this device
// only). The database is read only and freed as soon as the screen closes.

#import <AuthenticationServices/AuthenticationServices.h>
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "../Biometrics.h"
#include "../SharedStore.h"
#include "AutoFillVault.h"

#include "crypto/Crypto.h"

#include <QCoreApplication>

namespace
{
    void ensureCore()
    {
        static bool ready = false;
        if (ready) {
            return;
        }
        static int argc = 1;
        static char name[] = "KEEGOAutoFill";
        static char* argv[] = {name, nullptr};
        if (!QCoreApplication::instance()) {
            new QCoreApplication(argc, argv);
        }
        Crypto::init();
        ready = true;
    }

    NSString* ns(const QString& text)
    {
        return text.toNSString();
    }
} // namespace

@interface KeegoCredentialProvider : ASCredentialProviderViewController <UITableViewDataSource, UITableViewDelegate,
                                                                         UISearchBarDelegate, UITextFieldDelegate>
@end

@implementation KeegoCredentialProvider {
    AutoFillVault* _vault;
    dispatch_queue_t _queue; // every access to the database happens on this queue
    NSString* _serviceHost;
    NSArray<NSDictionary*>* _all;
    NSArray<NSDictionary*>* _suggested;
    NSArray<NSDictionary*>* _others;
    BOOL _triedBiometrics;

    UIView* _lockedView;
    UILabel* _message;
    UITextField* _password;
    UIButton* _unlockButton;
    UIButton* _biometricButton;
    UIActivityIndicatorView* _spinner;
    UISearchBar* _search;
    UITableView* _table;
}

- (instancetype)initWithNibName:(NSString*)nibName bundle:(NSBundle*)bundle
{
    self = [super initWithNibName:nibName bundle:bundle];
    if (self) {
        _vault = new AutoFillVault();
        _queue = dispatch_queue_create("keego.autofill.vault", DISPATCH_QUEUE_SERIAL);
    }
    return self;
}

- (void)dealloc
{
    AutoFillVault* vault = _vault;
    dispatch_sync(_queue, ^{
        delete vault;
    });
}

#pragma mark - interface

- (UIButton*)buttonWithTitle:(NSString*)title color:(UIColor*)color filled:(BOOL)filled action:(SEL)action
{
    UIButtonConfiguration* config = filled ? [UIButtonConfiguration filledButtonConfiguration]
                                           : [UIButtonConfiguration tintedButtonConfiguration];
    config.title = title;
    config.baseBackgroundColor = color;
    config.baseForegroundColor = filled ? UIColor.whiteColor : color;
    config.cornerStyle = UIButtonConfigurationCornerStyleLarge;
    config.contentInsets = NSDirectionalEdgeInsetsMake(14, 16, 14, 16);
    UIButton* button = [UIButton buttonWithConfiguration:config primaryAction:nil];
    [button addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
    return button;
}

- (void)viewDidLoad
{
    [super viewDidLoad];
    ensureCore();
    self.view.backgroundColor = UIColor.systemGroupedBackgroundColor;

    // top bar: Cancel, title
    UIButton* cancel = [UIButton buttonWithType:UIButtonTypeSystem];
    [cancel setTitle:NSLocalizedString(@"Cancel", nil) forState:UIControlStateNormal];
    cancel.titleLabel.font = [UIFont preferredFontForTextStyle:UIFontTextStyleBody];
    [cancel addTarget:self action:@selector(cancel) forControlEvents:UIControlEventTouchUpInside];
    UILabel* title = [[UILabel alloc] init];
    title.text = @"KEEGO";
    title.font = [UIFont preferredFontForTextStyle:UIFontTextStyleHeadline];
    for (UIView* view in @[ cancel, title ]) {
        view.translatesAutoresizingMaskIntoConstraints = NO;
        [self.view addSubview:view];
    }

    // locked state
    _lockedView = [[UIView alloc] init];
    _lockedView.translatesAutoresizingMaskIntoConstraints = NO;
    UIImageView* icon = [[UIImageView alloc] initWithImage:[UIImage systemImageNamed:@"key.fill"]];
    icon.tintColor = UIColor.systemBlueColor;
    icon.contentMode = UIViewContentModeScaleAspectFit;
    _message = [[UILabel alloc] init];
    _message.numberOfLines = 0;
    _message.textAlignment = NSTextAlignmentCenter;
    _message.textColor = UIColor.secondaryLabelColor;
    _password = [[UITextField alloc] init];
    _password.secureTextEntry = YES;
    _password.placeholder = NSLocalizedString(@"Password", nil);
    _password.borderStyle = UITextBorderStyleRoundedRect;
    _password.returnKeyType = UIReturnKeyGo;
    _password.delegate = self;
    _unlockButton = [self buttonWithTitle:NSLocalizedString(@"Unlock", nil)
                                    color:UIColor.systemBlueColor
                                   filled:YES
                                   action:@selector(unlockWithTypedPassword)];
    _biometricButton = [self buttonWithTitle:NSLocalizedString(@"Unlock with Face ID", nil)
                                       color:UIColor.systemGreenColor
                                      filled:NO
                                      action:@selector(unlockWithBiometrics)];
    _spinner = [[UIActivityIndicatorView alloc] init];
    _spinner.activityIndicatorViewStyle = UIActivityIndicatorViewStyleMedium;
    _spinner.hidesWhenStopped = YES;
    UIStackView* stack =
        [[UIStackView alloc] initWithArrangedSubviews:@[ icon, _message, _password, _unlockButton, _biometricButton, _spinner ]];
    stack.axis = UILayoutConstraintAxisVertical;
    stack.spacing = 14;
    stack.translatesAutoresizingMaskIntoConstraints = NO;
    [_lockedView addSubview:stack];
    [self.view addSubview:_lockedView];

    // unlocked state
    _search = [[UISearchBar alloc] init];
    _search.searchBarStyle = UISearchBarStyleMinimal;
    _search.placeholder = NSLocalizedString(@"Search", nil);
    _search.delegate = self;
    _search.translatesAutoresizingMaskIntoConstraints = NO;
    _search.hidden = YES;
    _table = [[UITableView alloc] initWithFrame:CGRectZero style:UITableViewStyleInsetGrouped];
    _table.dataSource = self;
    _table.delegate = self;
    _table.translatesAutoresizingMaskIntoConstraints = NO;
    _table.hidden = YES;
    _table.keyboardDismissMode = UIScrollViewKeyboardDismissModeOnDrag;
    [self.view addSubview:_search];
    [self.view addSubview:_table];

    UILayoutGuide* safe = self.view.safeAreaLayoutGuide;
    [NSLayoutConstraint activateConstraints:@[
        [cancel.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor constant:16],
        [cancel.topAnchor constraintEqualToAnchor:safe.topAnchor constant:8],
        [title.centerXAnchor constraintEqualToAnchor:safe.centerXAnchor],
        [title.centerYAnchor constraintEqualToAnchor:cancel.centerYAnchor],
        [_lockedView.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor constant:24],
        [_lockedView.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor constant:-24],
        [_lockedView.topAnchor constraintEqualToAnchor:cancel.bottomAnchor constant:24],
        [stack.leadingAnchor constraintEqualToAnchor:_lockedView.leadingAnchor],
        [stack.trailingAnchor constraintEqualToAnchor:_lockedView.trailingAnchor],
        [stack.topAnchor constraintEqualToAnchor:_lockedView.topAnchor],
        [icon.heightAnchor constraintEqualToConstant:48],
        [_lockedView.bottomAnchor constraintEqualToAnchor:stack.bottomAnchor],
        [_search.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor constant:8],
        [_search.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor constant:-8],
        [_search.topAnchor constraintEqualToAnchor:cancel.bottomAnchor constant:4],
        [_table.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor],
        [_table.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor],
        [_table.topAnchor constraintEqualToAnchor:_search.bottomAnchor],
        [_table.bottomAnchor constraintEqualToAnchor:self.view.bottomAnchor],
    ]];
    [self showLocked];
}

- (NSString*)biometricId
{
    return ns(Biometrics::idForName(SharedStore::databaseName()));
}

- (void)showLocked
{
    _lockedView.hidden = NO;
    _search.hidden = YES;
    _table.hidden = YES;
    const bool hasDatabase = !SharedStore::databasePath().isEmpty();
    _password.hidden = !hasDatabase;
    _unlockButton.hidden = !hasDatabase;
    const bool biometric = hasDatabase && Biometrics::available()
                           && Biometrics::hasSecret(Biometrics::idForName(SharedStore::databaseName()));
    _biometricButton.hidden = !biometric;
    if (biometric) {
        UIButtonConfiguration* config = _biometricButton.configuration;
        config.title = [NSString stringWithFormat:NSLocalizedString(@"Unlock with %@", nil), ns(Biometrics::kindName())];
        _biometricButton.configuration = config;
    }
    if (!hasDatabase) {
        _message.text = NSLocalizedString(
            @"No database is shared with AutoFill yet. Open KEEGO, unlock your database, then turn on "
            @"\"Use for AutoFill\" in Settings.",
            nil);
    } else {
        NSString* name = ns(SharedStore::databaseName());
        _message.text = _serviceHost.length
                            ? [NSString stringWithFormat:NSLocalizedString(@"Unlock %@ to fill in %@", nil), name, _serviceHost]
                            : [NSString stringWithFormat:NSLocalizedString(@"Unlock %@", nil), name];
    }
}

- (void)viewDidAppear:(BOOL)animated
{
    [super viewDidAppear:animated];
    if (!_triedBiometrics && !_biometricButton.hidden) {
        _triedBiometrics = YES;
        [self unlockWithBiometrics];
    }
}

#pragma mark - requests from iOS

- (void)prepareCredentialListForServiceIdentifiers:(NSArray<ASCredentialServiceIdentifier*>*)serviceIdentifiers
{
    ASCredentialServiceIdentifier* first = serviceIdentifiers.firstObject;
    _serviceHost = first ? ns(AutoFillVault::hostOf(QString::fromNSString(first.identifier))) : nil;
    if (self.isViewLoaded) {
        [self showLocked];
    }
}

- (void)prepareInterfaceToProvideCredentialForCredentialIdentity:(ASPasswordCredentialIdentity*)credentialIdentity
{
    [self prepareCredentialListForServiceIdentifiers:@[ credentialIdentity.serviceIdentifier ]];
}

- (void)provideCredentialWithoutUserInteractionForIdentity:(ASPasswordCredentialIdentity*)credentialIdentity
{
    // KEEGO always asks to unlock: nothing is filled without the user
    [self.extensionContext cancelRequestWithError:[NSError errorWithDomain:ASExtensionErrorDomain
                                                                      code:ASExtensionErrorCodeUserInteractionRequired
                                                                  userInfo:nil]];
}

- (void)prepareInterfaceForExtensionConfiguration
{
    _message.text = NSLocalizedString(@"KEEGO can now fill in your passwords. In KEEGO, turn on \"Use for AutoFill\" "
                                      @"in Settings so that your database is available here.",
                                      nil);
    _password.hidden = YES;
    _unlockButton.hidden = YES;
    _biometricButton.hidden = YES;
}

- (void)cancel
{
    [self.extensionContext cancelRequestWithError:[NSError errorWithDomain:ASExtensionErrorDomain
                                                                      code:ASExtensionErrorCodeUserCanceled
                                                                  userInfo:nil]];
}

#pragma mark - unlock

- (BOOL)textFieldShouldReturn:(UITextField*)textField
{
    [self unlockWithTypedPassword];
    return NO;
}

- (void)unlockWithTypedPassword
{
    NSString* password = _password.text ?: @"";
    _password.text = @"";
    [self unlockWithPassword:password fromBiometrics:NO];
}

- (void)unlockWithBiometrics
{
    __weak KeegoCredentialProvider* weakSelf = self;
    Biometrics::readSecret(Biometrics::idForName(SharedStore::databaseName()), QStringLiteral("Unlock your database"),
                           [weakSelf](bool ok, const QString& secret, const QString& problem) {
                               KeegoCredentialProvider* strongSelf = weakSelf;
                               if (!strongSelf) {
                                   return;
                               }
                               if (ok) {
                                   [strongSelf unlockWithPassword:ns(secret) fromBiometrics:YES];
                               } else if (problem != QLatin1String("cancelled")) {
                                   strongSelf->_message.text = ns(problem);
                               }
                           });
}

- (void)unlockWithPassword:(NSString*)password fromBiometrics:(BOOL)fromBiometrics
{
    [_spinner startAnimating];
    _unlockButton.enabled = NO;
    _biometricButton.enabled = NO;
    AutoFillVault* vault = _vault;
    const QString path = SharedStore::databasePath();
    const QString pass = QString::fromNSString(password);
    __weak KeegoCredentialProvider* weakSelf = self;
    dispatch_async(_queue, ^{
        QString error;
        const bool ok = vault->open(path, pass, &error);
        NSMutableArray<NSDictionary*>* rows = [NSMutableArray array];
        if (ok) {
            for (const VaultEntry& entry : vault->entries()) {
                [rows addObject:@{
                    @"uuid" : ns(entry.uuid),
                    @"title" : ns(entry.title),
                    @"user" : ns(entry.username),
                    @"host" : ns(entry.host),
                    @"totp" : @(entry.hasTotp),
                }];
            }
        }
        NSString* errorText = ns(error);
        dispatch_async(dispatch_get_main_queue(), ^{
            KeegoCredentialProvider* strongSelf = weakSelf;
            if (!strongSelf) {
                return;
            }
            [strongSelf->_spinner stopAnimating];
            strongSelf->_unlockButton.enabled = YES;
            strongSelf->_biometricButton.enabled = YES;
            if (!ok) {
                strongSelf->_message.text =
                    fromBiometrics ? NSLocalizedString(@"The password stored for Face ID no longer works. Type the "
                                                       @"password, then update Face ID in the KEEGO app.",
                                                       nil)
                                   : [NSString stringWithFormat:NSLocalizedString(@"Cannot unlock: %@", nil), errorText];
                return;
            }
            strongSelf->_all = rows;
            [strongSelf showEntries];
        });
    });
}

#pragma mark - entries

- (void)showEntries
{
    _lockedView.hidden = YES;
    _search.hidden = NO;
    _table.hidden = NO;
    [self applyFilter:@""];
}

- (void)applyFilter:(NSString*)filter
{
    NSMutableArray* suggested = [NSMutableArray array];
    NSMutableArray* others = [NSMutableArray array];
    const QString service = _serviceHost ? QString::fromNSString(_serviceHost) : QString();
    for (NSDictionary* row in _all) {
        if (filter.length) {
            NSString* haystack = [NSString stringWithFormat:@"%@ %@ %@", row[@"title"], row[@"user"], row[@"host"]];
            if ([haystack rangeOfString:filter options:NSCaseInsensitiveSearch].location == NSNotFound) {
                continue;
            }
        }
        if (AutoFillVault::hostMatches(QString::fromNSString(row[@"host"]), service)) {
            [suggested addObject:row];
        } else {
            [others addObject:row];
        }
    }
    _suggested = suggested;
    _others = others;
    [_table reloadData];
}

- (void)searchBar:(UISearchBar*)searchBar textDidChange:(NSString*)searchText
{
    [self applyFilter:searchText];
}

- (NSArray<NSDictionary*>*)rowsForSection:(NSInteger)section
{
    return section == 0 ? _suggested : _others;
}

- (NSInteger)numberOfSectionsInTableView:(UITableView*)tableView
{
    return 2;
}

- (NSInteger)tableView:(UITableView*)tableView numberOfRowsInSection:(NSInteger)section
{
    return [self rowsForSection:section].count;
}

- (NSString*)tableView:(UITableView*)tableView titleForHeaderInSection:(NSInteger)section
{
    if ([self rowsForSection:section].count == 0) {
        return nil;
    }
    if (section == 0) {
        return [NSString stringWithFormat:NSLocalizedString(@"For %@", nil), _serviceHost];
    }
    return NSLocalizedString(@"All entries", nil);
}

- (UITableViewCell*)tableView:(UITableView*)tableView cellForRowAtIndexPath:(NSIndexPath*)indexPath
{
    UITableViewCell* cell = [tableView dequeueReusableCellWithIdentifier:@"entry"];
    if (!cell) {
        cell = [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"entry"];
    }
    NSDictionary* row = [self rowsForSection:indexPath.section][indexPath.row];
    UIListContentConfiguration* content = [UIListContentConfiguration subtitleCellConfiguration];
    content.text = row[@"title"];
    NSString* user = row[@"user"];
    content.secondaryText = [row[@"totp"] boolValue]
                                ? [NSString stringWithFormat:@"%@  ·  %@", user, NSLocalizedString(@"one-time code", nil)]
                                : user;
    content.secondaryTextProperties.color = UIColor.secondaryLabelColor;
    content.image = [UIImage systemImageNamed:@"key.horizontal.fill"];
    content.imageProperties.tintColor = indexPath.section == 0 ? UIColor.systemGreenColor : UIColor.systemBlueColor;
    cell.contentConfiguration = content;
    return cell;
}

- (void)tableView:(UITableView*)tableView didSelectRowAtIndexPath:(NSIndexPath*)indexPath
{
    [tableView deselectRowAtIndexPath:indexPath animated:YES];
    NSString* uuid = [self rowsForSection:indexPath.section][indexPath.row][@"uuid"];
    AutoFillVault* vault = _vault;
    __weak KeegoCredentialProvider* weakSelf = self;
    dispatch_async(_queue, ^{
        const QString id = QString::fromNSString(uuid);
        NSString* user = ns(vault->username(id));
        NSString* password = ns(vault->password(id));
        NSString* code = ns(vault->totp(id));
        vault->close();
        dispatch_async(dispatch_get_main_queue(), ^{
            KeegoCredentialProvider* strongSelf = weakSelf;
            if (!strongSelf) {
                return;
            }
            if (code.length) {
                // the one-time code waits on the clipboard for 60 seconds, on this device only
                [UIPasteboard.generalPasteboard
                    setItems:@[ @{UTTypeUTF8PlainText.identifier : code} ]
                     options:@{
                         UIPasteboardOptionLocalOnly : @YES,
                         UIPasteboardOptionExpirationDate : [NSDate dateWithTimeIntervalSinceNow:60],
                     }];
            }
            ASPasswordCredential* credential = [ASPasswordCredential credentialWithUser:user password:password];
            [strongSelf.extensionContext completeRequestWithSelectedCredential:credential completionHandler:nil];
        });
    });
}

@end

// The extension starts in _NSExtensionMain (linker option -e). The static Qt libraries still ask for Qt's iOS
// application entry points, which are never called in an extension.
int main(int, char**)
{
    return 0;
}

extern "C" int qt_main_wrapper(int, char**)
{
    return 0;
}
