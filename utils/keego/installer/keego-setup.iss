; Installateur Windows de KEEGO (Inno Setup 6).
; Construit par utils\keego\make-installer.ps1 a partir d'un paquet portable deja assemble (make-portable.ps1),
; sans le fichier .portable : la version installee range ses reglages dans %APPDATA%\KEEGO, comme une
; application classique. Aucun reseau, aucune telemetrie, aucun service, aucune tache planifiee.
;
; Definitions attendues (ISCC /D...) :
;   SourceDir    dossier KEEGO-Portable assemble
;   AppVersion   ex. 2.8.0-keego0.1
;   RepoDir      racine du depot (licence, icone)
;   OutDir       dossier de sortie
;   SignTool     optionnel : nom de l'outil de signature declare par /S (sinon installateur non signe)

#ifndef SourceDir
  #error "SourceDir non defini"
#endif
#ifndef AppVersion
  #define AppVersion "2.8.0-keego0.1"
#endif

[Setup]
; Identifiant fixe : ne jamais le changer, il relie les mises a jour et la desinstallation
AppId={{5B6C2E1A-8E4F-4C7D-9A3B-6F2D1E0C4B71}
AppName=KEEGO
AppVersion={#AppVersion}
AppVerName=KEEGO {#AppVersion}
AppPublisher=KEEGO contributors (fork non officiel de KeePassXC)
AppComments=Gestionnaire de mots de passe, fork non officiel de KeePassXC
VersionInfoVersion=2.8.0.0
VersionInfoDescription=Installateur de KEEGO
DefaultDirName={autopf}\KEEGO
DefaultGroupName=KEEGO
DisableProgramGroupPage=yes
; Installation pour l'utilisateur courant par defaut (pas de droits administrateur) ;
; l'assistant propose aussi "pour tous les utilisateurs" (demande alors l'elevation)
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
; Licence de KEEGO en francais (GPL v2 ou v3) ; les mentions de droit d'auteur d'origine sont dans COPYING
LicenseFile={#RepoDir}\LICENCE-KEEGO.txt
SetupIconFile={#RepoDir}\share\windows\keepassxc.ico
UninstallDisplayIcon={app}\KEEGO-fichiers\KEEGO-app.exe
UninstallDisplayName=KEEGO
OutputDir={#OutDir}
OutputBaseFilename=KEEGO-{#AppVersion}-Setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; Ferme KEEGO (et son proxy navigateur) s'il tourne depuis le dossier installe, avec l'accord de l'utilisateur
CloseApplications=yes
RestartApplications=no
#ifdef SignTool
SignTool={#SignTool}
SignedUninstaller=yes
#endif

[Languages]
Name: "french"; MessagesFile: "compiler:Languages\French.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "kdbxassoc"; Description: "Ouvrir les fichiers .kdbx avec KEEGO"; GroupDescription: "Associations de fichiers :"; Flags: unchecked

[Files]
; Tout le paquet portable, sauf le marqueur .portable (sinon les reglages seraient ecrits dans Program Files)
Source: "{#SourceDir}\*"; DestDir: "{app}"; Excludes: "KEEGO-fichiers\.portable,KEEGO-fichiers\config\*"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
; Les raccourcis visent l'application elle-meme : l'icone epinglee a la barre des taches reste celle de KEEGO
Name: "{group}\KEEGO"; Filename: "{app}\KEEGO-fichiers\KEEGO-app.exe"; WorkingDir: "{app}\KEEGO-fichiers"
Name: "{group}\Lisez-moi KEEGO"; Filename: "{app}\KEEGO-fichiers\LISEZMOI-KEEGO.txt"
Name: "{group}\{cm:UninstallProgram,KEEGO}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\KEEGO"; Filename: "{app}\KEEGO-fichiers\KEEGO-app.exe"; WorkingDir: "{app}\KEEGO-fichiers"; Tasks: desktopicon

[Registry]
; Association .kdbx (optionnelle, decochee par defaut : ne pas prendre la place de KeePassXC sans accord)
Root: HKA; Subkey: "Software\Classes\.kdbx\OpenWithProgids"; ValueType: string; ValueName: "KEEGO.kdbx"; ValueData: ""; Flags: uninsdeletevalue; Tasks: kdbxassoc
Root: HKA; Subkey: "Software\Classes\KEEGO.kdbx"; ValueType: string; ValueName: ""; ValueData: "Base de donnees KEEGO"; Flags: uninsdeletekey; Tasks: kdbxassoc
Root: HKA; Subkey: "Software\Classes\KEEGO.kdbx\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\KEEGO-fichiers\KEEGO-app.exe,0"; Tasks: kdbxassoc
Root: HKA; Subkey: "Software\Classes\KEEGO.kdbx\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\KEEGO-fichiers\KEEGO-app.exe"" ""%1"""; Tasks: kdbxassoc

[Run]
Filename: "{app}\KEEGO-fichiers\KEEGO-app.exe"; Description: "{cm:LaunchProgram,KEEGO}"; Flags: nowait postinstall skipifsilent unchecked

[UninstallDelete]
; Fichiers que l'application peut creer a cote d'elle (manifeste du proxy navigateur)
Type: filesandordirs; Name: "{app}\KEEGO-fichiers\config"

[Code]
// A la desinstallation, retire l'enregistrement de l'extension navigateur (org.keego.browser) SEULEMENT s'il
// pointe vers cette installation : une version portable de KEEGO utilise les memes cles et doit rester intacte.
// Les reglages de l'utilisateur (%APPDATA%\KEEGO) et ses bases de donnees ne sont jamais supprimes.
procedure RemoveHostKeyIfOurs(const SubKey: String);
var
  Manifest, Content, AppDir: String;
  Lines: TArrayOfString;
  I: Integer;
begin
  if not RegQueryStringValue(HKCU, SubKey, '', Manifest) then
    exit;
  AppDir := Lowercase(ExpandConstant('{app}'));
  Content := '';
  if LoadStringsFromFile(Manifest, Lines) then
    for I := 0 to GetArrayLength(Lines) - 1 do
      Content := Content + Lines[I];
  // le manifeste JSON echappe les barres obliques inverses : comparer aussi sous cette forme
  StringChangeEx(Content, '\\', '\', True);
  if (Pos(AppDir, Lowercase(Manifest)) = 1) or (Pos(AppDir, Lowercase(Content)) > 0) then
    RegDeleteKeyIncludingSubkeys(HKCU, SubKey);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    RemoveHostKeyIfOurs('Software\Google\Chrome\NativeMessagingHosts\org.keego.browser');
    RemoveHostKeyIfOurs('Software\Chromium\NativeMessagingHosts\org.keego.browser');
    RemoveHostKeyIfOurs('Software\Microsoft\Edge\NativeMessagingHosts\org.keego.browser');
    RemoveHostKeyIfOurs('Software\Mozilla\NativeMessagingHosts\org.keego.browser');
  end;
end;
