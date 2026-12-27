# KEEGO for iOS / iPadOS: touch app reusing the KEEGO core (KDBX, crypto, keys).
# Standalone project, built with the Qt for iOS toolchain. See docs/keego-ios.md.
cmake_minimum_required(VERSION 3.16)
project(keego-ios VERSION 2.8.1 LANGUAGES C CXX OBJC OBJCXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

set(SRC "${CMAKE_CURRENT_SOURCE_DIR}/../src")

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Concurrent Gui Network Widgets)
find_package(ZLIB REQUIRED)

# Botan and Minizip come from vcpkg (arm64-ios / arm64-ios-simulator) through CMAKE_PREFIX_PATH
find_library(BOTAN_LIBRARY NAMES botan-3 REQUIRED)
find_path(BOTAN_INCLUDE_DIR botan/version.h PATH_SUFFIXES botan-3 REQUIRED)
find_library(MINIZIP_LIBRARY NAMES minizip REQUIRED)
find_path(MINIZIP_INCLUDE_DIR NAMES unzip.h PATH_SUFFIXES minizip REQUIRED)

set(KEEGO_CORE_SOURCES
    core/Alloc.cpp core/AutoTypeAssociations.cpp core/Base32.cpp core/Clock.cpp core/CustomData.cpp
    core/Database.cpp core/DatabaseStats.cpp core/Entry.cpp core/EntryAttachments.cpp
    core/EntryAttributes.cpp core/EntryPlaceholders.cpp core/EntrySearcher.cpp core/FileWatcher.cpp
    core/Group.cpp core/Merger.cpp core/Metadata.cpp core/ModifiableObject.cpp core/Resources.cpp
    core/TimeDelta.cpp core/TimeInfo.cpp core/Tools.cpp core/Totp.cpp
    crypto/Crypto.cpp crypto/CryptoHash.cpp crypto/Random.cpp crypto/SymmetricCipher.cpp
    crypto/kdf/Kdf.cpp crypto/kdf/AesKdf.cpp crypto/kdf/Argon2Kdf.cpp
    format/KeePass2.cpp format/KeePass2RandomStream.cpp format/KdbxReader.cpp format/KdbxWriter.cpp
    format/KdbxXmlReader.cpp format/KeePass2Reader.cpp format/KeePass2Writer.cpp
    format/Kdbx3Reader.cpp format/Kdbx3Writer.cpp format/Kdbx4Reader.cpp format/Kdbx4Writer.cpp
    format/KdbxXmlWriter.cpp
    keys/CompositeKey.cpp keys/FileKey.cpp keys/PasswordKey.cpp keys/ChallengeResponseKey.cpp
    keys/fido2/Fido2Keyring.cpp
    streams/HashedBlockStream.cpp streams/HashingStream.cpp streams/HmacBlockStream.cpp
    streams/LayeredStream.cpp streams/qtiocompressor.cpp streams/StoreDataStream.cpp
    streams/SymmetricCipherStream.cpp)
list(TRANSFORM KEEGO_CORE_SOURCES PREPEND "${SRC}/")

add_library(keego_core STATIC ${KEEGO_CORE_SOURCES} "${SRC}/keys/drivers/YubiKey.h" YubiKeyStub.cpp)
target_include_directories(keego_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/config" "${SRC}"
    SYSTEM "${BOTAN_INCLUDE_DIR}" "${MINIZIP_INCLUDE_DIR}")
target_compile_definitions(keego_core PUBLIC KPXC_BUILDING_CORE)
target_link_libraries(keego_core PUBLIC Qt6::Core Qt6::Concurrent Qt6::Gui
    "${BOTAN_LIBRARY}" "${MINIZIP_LIBRARY}" ZLIB::ZLIB)

# The app itself
# Identifiers. A paid Apple Developer team must own them; the AutoFill extension needs that paid team.
set(KEEGO_BUNDLE_ID "com.keego.mobile" CACHE STRING "Bundle identifier of the app")
set(KEEGO_APP_GROUP "group.${KEEGO_BUNDLE_ID}" CACHE STRING "App Group shared with the AutoFill extension")
option(KEEGO_IOS_AUTOFILL "Build the AutoFill extension (needs a paid Apple Developer membership to sign)" OFF)
option(KEEGO_WATCH_CARD "Settings card that sends one-time codes to the experimental Apple Watch app (OFF for the App Store build)" ON)
set(KEEGO_BUILD_NUMBER "1" CACHE STRING "Build number (CFBundleVersion): App Store Connect needs a higher number for each upload")
option(KEEGO_IOS_UI_TEST "Test build: scripted unlock through environment variables (never for releases)" OFF)
# App icon: asset catalog (1024 px, opaque, square; iOS rounds the corners itself)
set(KEEGO_ICON_CATALOG "${CMAKE_CURRENT_SOURCE_DIR}/Assets.xcassets")
set_source_files_properties(${KEEGO_ICON_CATALOG} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
# Apple privacy manifest (required reasons for the file, user defaults and boot time APIs; no tracking, no data collected)
set(KEEGO_PRIVACY_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/PrivacyInfo.xcprivacy")
set_source_files_properties(${KEEGO_PRIVACY_MANIFEST} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

qt_add_executable(keego-ios MACOSX_BUNDLE main.cpp MainWindow.cpp MainWindow.h FilePicker.h FilePicker.mm Biometrics.h Biometrics.mm SiteIcons.h SiteIcons.cpp
    SharedStore.h SharedStore.mm OtpQr.h OtpQr.cpp ExtraScreens.h ExtraScreens.cpp QrScanner.h QrScanner.mm WatchSync.h WatchSync.mm
    SecureClipboard.h SecureClipboard.mm
    ${KEEGO_ICON_CATALOG} ${KEEGO_PRIVACY_MANIFEST})
target_link_libraries(keego-ios PRIVATE keego_core Qt6::Widgets Qt6::Network "-framework UIKit" "-framework UniformTypeIdentifiers"
    "-framework LocalAuthentication" "-framework Security"
    "-framework AVFoundation" "-framework CoreImage" "-framework PhotosUI" "-framework WatchConnectivity")
if(KEEGO_WATCH_CARD)
    target_compile_definitions(keego-ios PRIVATE KEEGO_WATCH_CARD)
endif()
if(KEEGO_IOS_UI_TEST)
    target_compile_definitions(keego-ios PRIVATE KEEGO_IOS_UI_TEST)
    target_sources(keego-ios PRIVATE autofill/AutoFillVault.cpp) # scripted test of the AutoFill matching
endif()
# QrScanner.mm uses ARC (Objective-C automatic memory management); the other Objective-C++ files do not
set_source_files_properties(QrScanner.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
qt_add_resources(keego-ios keego_res PREFIX "/" FILES keego-icon.png)

set_target_properties(keego-ios PROPERTIES
    OUTPUT_NAME "KEEGO"
    MACOSX_BUNDLE_GUI_IDENTIFIER "${KEEGO_BUNDLE_ID}"
    MACOSX_BUNDLE_BUNDLE_NAME "KEEGO"
    MACOSX_BUNDLE_BUNDLE_VERSION "${KEEGO_BUILD_NUMBER}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${KEEGO_BUNDLE_ID}"
    XCODE_ATTRIBUTE_MARKETING_VERSION "${PROJECT_VERSION}"
    XCODE_ATTRIBUTE_CURRENT_PROJECT_VERSION "${KEEGO_BUILD_NUMBER}"
    XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon"
    XCODE_ATTRIBUTE_GENERATE_INFOPLIST_FILE "YES"
    XCODE_ATTRIBUTE_INFOPLIST_KEY_NSCameraUsageDescription "KEEGO uses the camera to scan the QR code of a one-time code. The images are analysed on the device and never stored or sent."
    XCODE_ATTRIBUTE_INFOPLIST_KEY_NSFaceIDUsageDescription "KEEGO unlocks your database with Face ID so that you do not have to type the password."
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
    XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "16.0")

target_compile_definitions(keego-ios PRIVATE KEEGO_APP_GROUP_ID="${KEEGO_APP_GROUP}")

if(KEEGO_IOS_AUTOFILL)
    # the app: App Group (shared encrypted copy, shared Keychain item for Face ID) and the AutoFill capability
    configure_file(autofill/autofill.entitlements.in "${CMAKE_CURRENT_BINARY_DIR}/keego.entitlements" @ONLY)
    set_target_properties(keego-ios PROPERTIES
        XCODE_ATTRIBUTE_CODE_SIGN_ENTITLEMENTS "${CMAKE_CURRENT_BINARY_DIR}/keego.entitlements")

    # the AutoFill extension (UIKit only, no Qt widgets; reads the database with the KEEGO core)
    configure_file(autofill/Info.plist.in "${CMAKE_CURRENT_BINARY_DIR}/autofill-Info.plist" @ONLY)
    set(KEEGO_EXT_PRIVACY_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/autofill/PrivacyInfo.xcprivacy")
    set_source_files_properties(${KEEGO_EXT_PRIVACY_MANIFEST} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    add_executable(keego-autofill MACOSX_BUNDLE
        autofill/CredentialProvider.mm autofill/AutoFillVault.h autofill/AutoFillVault.cpp
        Biometrics.h Biometrics.mm SharedStore.h SharedStore.mm ${KEEGO_EXT_PRIVACY_MANIFEST})
    target_include_directories(keego-autofill PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(keego-autofill PRIVATE KEEGO_APP_GROUP_ID="${KEEGO_APP_GROUP}")
    target_link_libraries(keego-autofill PRIVATE keego_core
        "-framework UIKit" "-framework AuthenticationServices" "-framework UniformTypeIdentifiers"
        "-framework LocalAuthentication" "-framework Security")
    target_link_options(keego-autofill PRIVATE "-e" "_NSExtensionMain")
    # no Qt platform plugin in the extension: it has no QGuiApplication (and the plugin expects main())
    qt_import_plugins(keego-autofill NO_DEFAULT)
    # the extension has its own entry point: not Qt's _qt_main_wrapper
    set_target_properties(keego-autofill PROPERTIES qt_no_entrypoint TRUE)
    set_target_properties(keego-autofill PROPERTIES
        OUTPUT_NAME "KEEGOAutoFill"
        BUNDLE_EXTENSION "appex"
        XCODE_PRODUCT_TYPE "com.apple.product-type.app-extension"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/autofill-Info.plist"
        XCODE_ATTRIBUTE_INFOPLIST_FILE "${CMAKE_CURRENT_BINARY_DIR}/autofill-Info.plist"
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${KEEGO_BUNDLE_ID}.autofill"
        XCODE_ATTRIBUTE_CODE_SIGN_ENTITLEMENTS "${CMAKE_CURRENT_BINARY_DIR}/keego.entitlements"
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
        XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "16.0"
        XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC "YES"
        XCODE_ATTRIBUTE_SKIP_INSTALL "YES")
    set_target_properties(keego-ios PROPERTIES XCODE_EMBED_APP_EXTENSIONS keego-autofill)
endif()
