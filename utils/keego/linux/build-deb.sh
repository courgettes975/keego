#!/usr/bin/env bash
# Construit le paquet Debian de KEEGO (amd64) dans un systeme Debian (conteneur debian:trixie conseille).
#
#   build-deb.sh <dossier-source> <dossier-sortie> [version]
#
# Disposition du paquet :
#   /opt/keego/...                          tout le programme (prefixe CMake), aucun fichier commun avec KeePassXC
#   /usr/bin/keego, keego-cli, keego-proxy  liens vers /opt/keego/bin
#   /usr/share/applications/org.keego.KEEGO.desktop et l'icone org.keego.KEEGO (menu des applications)
# Reglages de l'utilisateur : ~/.config/keego et ~/.local/state/keego (jamais ceux de KeePassXC).
# Aucun service, aucune tache planifiee, aucun script de maintenance (preinst/postinst) : rien ne s'execute en root
# a l'installation. Aucun acces reseau a l'execution par defaut (KPXC_FEATURE_UPDATES desactive).
set -euo pipefail

SRC=${1:?dossier source}
OUT=${2:?dossier de sortie}
VERSION=${3:-2.8.0-keego0.1}
RUN_TESTS=${RUN_TESTS:-1}
PREFIX=/opt/keego
WORK=/tmp/keego-deb
export DEBIAN_FRONTEND=noninteractive

echo "== Dependances de construction"
apt-get update -qq
apt-get install -y -qq --no-install-recommends \
    build-essential cmake ninja-build pkgconf file dpkg-dev ca-certificates \
    qt6-base-dev qt6-base-private-dev qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools qt6-svg-dev \
    libbotan-3-dev zlib1g-dev libminizip-dev libpcsclite-dev libqrencode-dev libreadline-dev \
    libx11-dev libxi-dev libxtst-dev libkeyutils-dev libusb-1.0-0-dev >/dev/null

echo "== Copie des sources"
rm -rf "$WORK"
mkdir -p "$WORK/src" "$WORK/build" "$WORK/root"
# Copie (le dossier monte peut etre lent ou en lecture seule) ; .git est exclu, le commit est passe a part
tar -C "$SRC" --exclude=.git -cf - . | tar -C "$WORK/src" -xf -

echo "== Configuration et compilation"
cmake -S "$WORK/src" -B "$WORK/build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$PREFIX" \
    -DWITH_TESTS=$([ "$RUN_TESTS" = 1 ] && echo ON || echo OFF) \
    -DWITH_GUI_TESTS=OFF \
    -DKPXC_FEATURE_DOCS=OFF \
    -DKPXC_FEATURE_UPDATES=OFF \
    -DGIT_HEAD_OVERRIDE="${KEEGO_COMMIT:-}"
cmake --build "$WORK/build"

if [ "$RUN_TESTS" = 1 ]; then
    echo "== Tests"
    # le resultat est ecrit dans le dossier de sortie ; un echec n'arrete pas la construction du paquet
    # utilisateur ordinaire (les tests de droits d'acces n'ont pas de sens en root) et locale UTF-8
    id keegotest >/dev/null 2>&1 || useradd -m keegotest
    chown -R keegotest "$WORK/build"
    su keegotest -c "cd '$WORK/build' && LANG=C.UTF-8 LC_ALL=C.UTF-8 QT_QPA_PLATFORM=offscreen ctest --output-on-failure -j$(nproc)" \
        >"$OUT/tests-linux.txt" 2>&1 && echo "Tests : tous reussis" || echo "Tests : echecs, voir tests-linux.txt"
    chown -R root:root "$WORK/build"
    tail -n 5 "$OUT/tests-linux.txt"
fi

echo "== Installation dans l'arborescence du paquet"
DESTDIR="$WORK/root" cmake --install "$WORK/build"
ROOT=$WORK/root

# Les fichiers d'integration installes par CMake sous /opt (bureau, mime, polkit, metainfo) portent les noms de
# KeePassXC : sans effet a cet endroit, on les retire pour eviter toute confusion.
rm -rf "$ROOT$PREFIX/share/applications" "$ROOT$PREFIX/share/mime" "$ROOT$PREFIX/share/polkit-1" \
       "$ROOT$PREFIX/share/metainfo" "$ROOT$PREFIX/share/icons"

# Commandes
mkdir -p "$ROOT/usr/bin"
ln -s "$PREFIX/bin/keego" "$ROOT/usr/bin/keego"
ln -s "$PREFIX/bin/keepassxc-cli" "$ROOT/usr/bin/keego-cli"
ln -s "$PREFIX/bin/keego-proxy" "$ROOT/usr/bin/keego-proxy"

# Menu des applications (nom de fichier = QGuiApplication::desktopFileName de KEEGO)
mkdir -p "$ROOT/usr/share/applications"
cat >"$ROOT/usr/share/applications/org.keego.KEEGO.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=KEEGO
GenericName=Gestionnaire de mots de passe
GenericName[en]=Password Manager
Comment=Gestionnaire de mots de passe (fork non officiel de KeePassXC)
Comment[en]=Password manager (unofficial fork of KeePassXC)
Exec=/opt/keego/bin/keego %f
TryExec=/opt/keego/bin/keego
Icon=org.keego.KEEGO
StartupWMClass=keego
StartupNotify=true
Terminal=false
Categories=Utility;Security;Qt;
Keywords=password;passwords;keepass;kdbx;mot de passe;
MimeType=application/x-keepass2;
EOF

# Icone (meme dessin que l'icone Windows et macOS de KEEGO)
ICONS="$WORK/src/share/icons/application"
install -Dm644 "$ICONS/scalable/apps/keepassxc.svg" "$ROOT/usr/share/icons/hicolor/scalable/apps/org.keego.KEEGO.svg"
for s in 16 24 32 48 64 128 256; do
    f="$ICONS/${s}x${s}/apps/keepassxc.png"
    [ -f "$f" ] && install -Dm644 "$f" "$ROOT/usr/share/icons/hicolor/${s}x${s}/apps/org.keego.KEEGO.png"
done

# Documentation et licences (exigees par Debian dans /usr/share/doc/<paquet>)
DOC="$ROOT/usr/share/doc/keego"
mkdir -p "$DOC"
install -m644 "$WORK/src/COPYING" "$DOC/copyright"
install -m644 "$WORK/src/LICENCE-KEEGO.txt" "$DOC/"
for f in LICENSE.GPL-2 LICENSE.GPL-3 LICENSE.LGPL-2.1 LICENSE.LGPL-3 LICENSE.BSD LICENSE.MIT LICENSE.CC0 LICENSE.OFL \
         LICENSE.NOKIA-LGPL-EXCEPTION; do install -m644 "$WORK/src/$f" "$DOC/"; done
printf 'KEEGO %s (base KeePassXC 2.8.0)\nCommit: %s\n' "$VERSION" "${KEEGO_COMMIT:-inconnu}" >"$DOC/VERSION"

# Dependances : calculees a partir des bibliotheques reellement liees (dpkg-shlibdeps)
# Les sources viennent d'un disque Windows (tout y parait executable) : droits normaux pour /usr/share
find "$ROOT/usr/share" -type f -exec chmod 644 {} +

echo "== Dependances du paquet"
ELF=$(find "$ROOT$PREFIX" -type f -exec sh -c 'file -b "$1" | grep -q "^ELF" && echo "$1"' _ {} \;)
mkdir -p "$WORK/shlibs/debian"
printf 'Source: keego\n\nPackage: keego\nArchitecture: any\n' >"$WORK/shlibs/debian/control"
DEPENDS=$(cd "$WORK/shlibs" && dpkg-shlibdeps -O -l"$ROOT$PREFIX/lib" $ELF 2>/dev/null | sed -n 's/^shlibs:Depends=//p')
echo "$DEPENDS"

SIZE=$(du -sk --exclude=DEBIAN "$ROOT" | cut -f1)
mkdir -p "$ROOT/DEBIAN"
cat >"$ROOT/DEBIAN/control" <<EOF
Package: keego
Version: $VERSION
Architecture: amd64
Maintainer: KEEGO contributors <noreply@keego.invalid>
Installed-Size: $SIZE
Depends: $DEPENDS
Recommends: pcscd
Section: utils
Priority: optional
Homepage: https://github.com/courgettes975/keego
Description: gestionnaire de mots de passe, fork non officiel de KeePassXC
 KEEGO est un fork non officiel de KeePassXC 2.8.0 : bases KDBX compatibles,
 coffre de certificats, gestion des cles SSH et des secrets de developpement.
 Installe dans /opt/keego, a cote d'un eventuel KeePassXC, sans partager ses
 reglages (~/.config/keego). Aucune telemetrie, aucun reseau par defaut.
EOF

# Empreintes des fichiers du paquet (verifiables par debsums ou dpkg --verify)
(cd "$ROOT" && find . -path ./DEBIAN -prune -o -type f -print | sed 's|^\./||' | sort | xargs md5sum) >"$ROOT/DEBIAN/md5sums"

echo "== Construction du .deb"
DEB="$OUT/keego_${VERSION}_amd64.deb"
dpkg-deb --root-owner-group -Zxz --build "$ROOT" "$DEB"
(cd "$OUT" && sha256sum "$(basename "$DEB")" >"$(basename "$DEB").sha256")
dpkg-deb --info "$DEB" | sed -n '1,25p'
echo "Paquet : $DEB"
