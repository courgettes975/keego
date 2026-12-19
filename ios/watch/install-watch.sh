#!/bin/zsh
# KEEGO pour Apple Watch : compile l'app Watch, la signe avec l'equipe Apple Developer et l'installe sur la Watch
# appairee a l'iPhone branche. A lancer dans le Terminal du Mac (pas par SSH : la signature a besoin du trousseau).
#
# Avant : iPhone branche, deverrouille ; Watch deverrouillee, au poignet, avec le Mode developpeur active
# (Reglages > Confidentialite et securite > Mode developpeur) ; app KEEGO deja installee sur l'iPhone
# (Installer-KEEGO-AutoFill.command).
set -e
B=$HOME/keego-build
SRC=$B/ios-app/ios/watch
exec > >(tee $B/watch-run.log) 2>&1
echo "Demarrage : $(date)"
TEAM=${KEEGO_TEAM:-ES4YP8B6LY}
BUNDLE=com.richardlavallee.keego
echo "Equipe : $TEAM"

# 1. la Watch doit etre visible par Xcode
ID_PATTERN='[0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12}|[0-9A-Fa-f]{8}-[0-9A-Fa-f]{16}'
WATCH=$(xcrun devicectl list devices 2>/dev/null | grep -i "watch" | grep -v -i "simulated\|unavailable" | head -1 | grep -o -E "$ID_PATTERN" | head -1)
if [ -z "$WATCH" ]; then
  echo "Aucune Apple Watch visible par le Mac. Liste actuelle :"
  xcrun devicectl list devices 2>&1 | cut -c1-150
  echo
  echo "Verifiez : iPhone branche et deverrouille, Watch deverrouillee et au poignet, Mode developpeur actif sur la"
  echo "Watch, puis dans Xcode : Window > Devices and Simulators doit montrer la Watch sous l'iPhone."
  exit 1
fi
echo "Watch : $WATCH"

# 2. compilation et signature (Xcode cree le profil et enregistre la Watch dans votre compte)
rm -rf $B/build-watch-dev
xcodebuild -project $SRC/KEEGOWatch.xcodeproj -scheme KEEGOWatch -configuration Release -destination "id=$WATCH" \
  SYMROOT=$B/build-watch-dev OBJROOT=$B/build-watch-dev/obj DEVELOPMENT_TEAM=$TEAM CODE_SIGN_STYLE=Automatic \
  PRODUCT_BUNDLE_IDENTIFIER=$BUNDLE.watchkitapp KEEGO_COMPANION_BUNDLE_ID=$BUNDLE \
  -allowProvisioningUpdates -allowProvisioningDeviceRegistration build > $B/watch-build.log 2>&1 || true
grep -E "BUILD (SUCC|FAIL)|error:" $B/watch-build.log | sort -u | head -10
APP=$B/build-watch-dev/Release-watchos/KEEGOWatch.app
[ -d "$APP" ] || { echo "Pas d'app compilee : voir $B/watch-build.log"; exit 1; }

# 3. installation sur la Watch et lancement
xcrun devicectl device install app --device $WATCH $APP
xcrun devicectl device process launch --device $WATCH $BUNDLE.watchkitapp || echo "Ouvrez KEEGO sur la Watch."
echo "Termine. Ensuite, sur l'iPhone : KEEGO > Reglages > Envoyer les codes a l'Apple Watch."
