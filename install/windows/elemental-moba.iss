; [U-593] Elemental MOBA — the Windows setup (Inno Setup 6). Made by .github/workflows/build.yml:
;   ISCC /DAppVersion=0.35.193 "/DVersionLine=Elemental MOBA 0.35.193 (protocol 35, commit b5bc0f3)" /DSourceDir=<staged game> /O<out> elemental-moba.iss
; Installs for the current user (no administrator needed), in %LOCALAPPDATA%\Programs\Elemental MOBA: the game
; writes its settings, replays and own champions into its own folder, which Program Files would not allow.
; Installing again updates in place; uninstalling keeps what the game made itself.
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef VersionLine
  #define VersionLine "Elemental MOBA " + AppVersion
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist"
#endif

[Setup]
AppId={{19632D6C-70D4-4BCE-806D-62189C0054D6}
AppName=Elemental MOBA
AppVersion={#AppVersion}
AppVerName={#VersionLine}
AppPublisher=Gyerchak
AppPublisherURL=https://github.com/Gyerchak/elemental-moba
AppSupportURL=https://github.com/Gyerchak/elemental-moba/issues
DefaultDirName={autopf}\Elemental MOBA
DefaultGroupName=Elemental MOBA
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
OutputBaseFilename=elemental-moba-setup-{#AppVersion}
SetupIconFile=..\icons\elemental-moba.ico
UninstallDisplayIcon={app}\elemental_moba.exe
UninstallDisplayName=Elemental MOBA
VersionInfoVersion={#AppVersion}
VersionInfoProductTextVersion={#VersionLine}
LicenseFile=..\..\LICENSE
WizardStyle=modern
Compression=lzma2
SolidCompression=no
CloseApplications=yes

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "pl"; MessagesFile: "compiler:Languages\Polish.isl"

[CustomMessages]
en.Server=Elemental MOBA Server
pl.Server=Serwer Elemental MOBA
en.ChampionMaker=Champion maker
pl.ChampionMaker=Kreator bohaterów
en.MapMaker=Map maker
pl.MapMaker=Twórca mapy
en.ItemMaker=Item maker
pl.ItemMaker=Kreator przedmiotów
en.LoadoutMaker=Loadout maker
pl.LoadoutMaker=Kreator zestawów
en.UnitMaker=Unit maker
pl.UnitMaker=Kreator jednostek

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Excludes: "\custom_champions\*.champ,\custom_maps\*.emap"; Flags: ignoreversion recursesubdirs createallsubdirs
; stage.sh copies only the defaults listed in game-files.txt. These become the player's files on first install.
Source: "{#SourceDir}\custom_champions\*.champ"; DestDir: "{app}\custom_champions"; Flags: onlyifdoesntexist uninsneveruninstall
Source: "{#SourceDir}\custom_maps\*.emap"; DestDir: "{app}\custom_maps"; Flags: onlyifdoesntexist uninsneveruninstall

[Icons]
Name: "{group}\Elemental MOBA"; Filename: "{app}\elemental_moba.exe"; WorkingDir: "{app}"
Name: "{group}\{cm:Server}"; Filename: "{app}\em_server.exe"; WorkingDir: "{app}"
Name: "{group}\{cm:ChampionMaker}"; Filename: "{app}\em_champion_maker.exe"; WorkingDir: "{app}"
Name: "{group}\{cm:MapMaker}"; Filename: "{app}\em_map_maker.exe"; WorkingDir: "{app}"
Name: "{group}\{cm:ItemMaker}"; Filename: "{app}\em_item_maker.exe"; WorkingDir: "{app}"
Name: "{group}\{cm:LoadoutMaker}"; Filename: "{app}\em_loadout_maker.exe"; WorkingDir: "{app}"
Name: "{group}\{cm:UnitMaker}"; Filename: "{app}\em_unit_maker.exe"; WorkingDir: "{app}"
Name: "{group}\{cm:UninstallProgram,Elemental MOBA}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Elemental MOBA"; Filename: "{app}\elemental_moba.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\elemental_moba.exe"; WorkingDir: "{app}"; Description: "{cm:LaunchProgram,Elemental MOBA}"; Flags: nowait postinstall skipifsilent
