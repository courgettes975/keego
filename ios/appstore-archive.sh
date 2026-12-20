#!/bin/zsh
# KEEGO pour l'App Store : configure (sans carte Apple Watch, sans mode test), compile et cree l'archive signee avec l'equipe
# Apple Developer, puis l'ouvre dans Xcode (Organizer) pour la distribuer. A lancer dans le Terminal du Mac, pas par SSH.
# usage : appstore-archive.sh            (archive signee)
#         KEEGO_UNSIGNED=1 appstore-archive.sh   (controle sans signature : verifie le contenu de l'archive)
set -e
B=$HOME/keego-build
export PATH="$B/bin:$B/venv/bin:$PATH"
exec > >(tee $B/appstore-run.log) 2>&1
echo "Demarrage : $(date)"
TEAM=ES4YP8B6LY
BUNDLE=com.richardlavallee.keego
BUILD=$(date +%y%m%d%H%M)          # numero de build : doit augmenter a chaque envoi vers App Store Connect
V=$B/vcpkg-ios/arm64-ios
OUT=$B/build-ios-store
ARCH=$B/archive/KEEGO-$BUILD.xcarchive
[ -n "$KEEGO_UNSIGNED" ] && ARCH=$B/archive/KEEGO-unsigned-$BUILD.xcarchive
mkdir -p $B/archive
echo "Equipe $TEAM, identifiant $BUNDLE, build $BUILD"

rm -rf $OUT
cmake -S $B/ios-app/ios -B $OUT -G Xcode -DCMAKE_BUILD_TYPE=Release \
  -DKEEGO_IOS_AUTOFILL=ON -DKEEGO_WATCH_CARD=OFF -DKEEGO_IOS_UI_TEST=OFF \
  -DKEEGO_BUNDLE_ID=$BUNDLE -DKEEGO_BUILD_NUMBER=$BUILD \
  -DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM=$TEAM -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic \
  -DCMAKE_TOOLCHAIN_FILE=$B/Qt/6.8.3/ios/lib/cmake/Qt6/qt.toolchain.cmake -DQT_HOST_PATH=$B/Qt/6.8.3/macos \
  -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64 \
  "-DCMAKE_PREFIX_PATH=$B/Qt/6.8.3/ios;$V" "-DCMAKE_FIND_ROOT_PATH=$V" > $B/store-cfg.log 2>&1
echo "Configuration terminee."

SIGN=(-allowProvisioningUpdates)
[ -n "$KEEGO_UNSIGNED" ] && SIGN=(CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO)
cd $OUT
xcodebuild archive -project keego-ios.xcodeproj -scheme keego-ios -configuration Release \
  -destination "generic/platform=iOS" -archivePath $ARCH SKIP_INSTALL=NO "${SIGN[@]}" > $B/store-build.log 2>&1 || true
grep -E "ARCHIVE (SUCC|FAIL)|error:" $B/store-build.log | grep -v "ld: warning" | sort -u | head -10
[ -d "$ARCH" ] || { echo "Pas d'archive : voir $B/store-build.log"; exit 1; }

APP=$(ls -d $ARCH/Products/Applications/*.app 2>/dev/null | head -1)
echo "=== Controle de l'archive : $APP"
[ -n "$APP" ] || { echo "Aucune app dans l'archive"; ls -R $ARCH/Products | head; exit 1; }
echo "Version : $(plutil -extract CFBundleShortVersionString raw $APP/Info.plist) ($(plutil -extract CFBundleVersion raw $APP/Info.plist))"
echo "Identifiant : $(plutil -extract CFBundleIdentifier raw $APP/Info.plist)"
echo "Manifeste de confidentialite app       : $([ -f $APP/PrivacyInfo.xcprivacy ] && echo oui || echo MANQUANT)"
echo "Manifeste de confidentialite extension : $([ -f $APP/PlugIns/KEEGOAutoFill.appex/PrivacyInfo.xcprivacy ] && echo oui || echo MANQUANT)"
echo "Mode test (KEEGO_TEST_DB) dans l'app   : $(strings -a $APP/KEEGO | grep -c KEEGO_TEST_DB) occurrence(s) (doit etre 0)"
echo "Carte Apple Watch active               : $(strings -a $APP/KEEGO | grep -c 'Send codes to Apple Watch') (le texte peut rester, la carte est masquee)"
echo "Chiffrement (ITSAppUsesNonExemptEncryption) : $(plutil -extract ITSAppUsesNonExemptEncryption raw $APP/Info.plist 2>/dev/null || echo 'non defini : App Store Connect posera la question')"
if [ -z "$KEEGO_UNSIGNED" ]; then
  codesign -dvv $APP 2>&1 | grep -E "Authority|TeamIdentifier" | head -3
  echo "Archive : $ARCH"
  open "$ARCH"
  echo "Termine. Xcode s'ouvre sur l'Organizer : Distribute App > App Store Connect > Upload."
else
  echo "Controle sans signature termine (rien a envoyer)."
fi
