# KEEGO for iOS / iPadOS: touch app reusing the KEEGO core (KDBX, crypto, keys).
# Standalone project, built with the Qt for iOS toolchain. See docs/keego-ios.md.
cmake_minimum_required(VERSION 3.16)
project(keego-ios VERSION 0.1.0 LANGUAGES C CXX OBJC OBJCXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

set(SRC "${CMAKE_CURRENT_SOURCE_DIR}/../src")

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Concurrent Gui Widgets)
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
option(KEEGO_IOS_UI_TEST "Test build: scripted unlock through environment variables (never for releases)" OFF)
# App icon: asset catalog (1024 px, opaque, square; iOS rounds the corners itself)
set(KEEGO_ICON_CATALOG "${CMAKE_CURRENT_SOURCE_DIR}/Assets.xcassets")
set_source_files_properties(${KEEGO_ICON_CATALOG} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

qt_add_executable(keego-ios MACOSX_BUNDLE main.cpp MainWindow.cpp MainWindow.h ${KEEGO_ICON_CATALOG})
target_link_libraries(keego-ios PRIVATE keego_core Qt6::Widgets)
if(KEEGO_IOS_UI_TEST)
    target_compile_definitions(keego-ios PRIVATE KEEGO_IOS_UI_TEST)
endif()
set_target_properties(keego-ios PROPERTIES
    OUTPUT_NAME "KEEGO"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.keego.mobile"
    MACOSX_BUNDLE_BUNDLE_NAME "KEEGO"
    MACOSX_BUNDLE_BUNDLE_VERSION "1"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1.0"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "com.keego.mobile"
    XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon"
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
    XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "16.0")
