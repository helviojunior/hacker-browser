; Hacker Browser - instalador com WIZARD (Inno Setup 6).
; -----------------------------------------------------------------------------
; Substitui o mini_installer silencioso do Chromium por um instalador gráfico
; de verdade: telas de boas-vindas, pasta de instalação, atalhos, progresso e
; conclusão (com opção de abrir o navegador). Entra em "Adicionar/Remover
; programas" e, por usar um AppId FIXO + limpeza da pasta, SUBSTITUI a versão
; anterior ao reinstalar (não acumula versões lado a lado como o updater do
; Chromium fazia).
;
; Compilado por packaging/windows/package.ps1 via ISCC, que passa estes
; símbolos com /D:
;   SrcDir   pasta com os arquivos do navegador (o mesmo "stage" do .zip)
;   AppVer   versão (do arquivo VERSION; ex.: 0.1.0-dev)
;   OutDir   pasta de saída (dist)
;   OutName  nome base do .exe gerado (sem extensão)
;   AppCpu   x64 | arm64
; -----------------------------------------------------------------------------

#ifndef SrcDir
  #error Defina SrcDir via ISCC: /DSrcDir=<pasta com chrome.exe>
#endif
#ifndef AppVer
  #define AppVer "0.0.0-dev"
#endif
#ifndef OutDir
  #define OutDir "."
#endif
#ifndef OutName
  #define OutName "hacker-browser-setup"
#endif
#ifndef AppCpu
  #define AppCpu "x64"
#endif

[Setup]
; AppId FIXO: é a identidade do produto. Mantê-lo constante entre builds faz o
; instalador RECONHECER e SUBSTITUIR a instalação anterior (upgrade in-place),
; em vez de instalar uma cópia nova em paralelo.
AppId={{8F3A1C7E-2B9D-4E56-A0F1-48A2C6B7D9E0}
AppName=Hacker Browser
AppVersion={#AppVer}
AppVerName=Hacker Browser {#AppVer}
AppPublisher=Hacker Browser
VersionInfoVersion=0.1.0
DefaultDirName={autopf}\Hacker Browser
DefaultGroupName=Hacker Browser
DisableProgramGroupPage=yes
UninstallDisplayName=Hacker Browser {#AppVer}
UninstallDisplayIcon={app}\chrome.exe
OutputDir={#OutDir}
OutputBaseFilename={#OutName}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; Build x64; exige Windows 64-bit.
#if AppCpu == "arm64"
ArchitecturesAllowed=arm64
ArchitecturesInstallIn64BitMode=arm64
#else
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#endif
; Instala em Program Files -> pede elevação (UAC) uma vez.
PrivilegesRequired=admin
; Se o navegador estiver aberto ao atualizar, oferece fechá-lo automaticamente.
CloseApplications=yes
CloseApplicationsFilter=chrome.exe,chrome_proxy.exe,crashpad_handler.exe
RestartApplications=no

[Languages]
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[InstallDelete]
; Antes de copiar, remove o conteúdo da instalação anterior na MESMA pasta
; (ex.: arquivos de uma versão do Chromium diferente que ficariam órfãos).
; Garante que a versão nova SUBSTITUA a antiga por completo.
Type: filesandordirs; Name: "{app}\*"

[Files]
; Payload = todos os arquivos do navegador (o mesmo conjunto do .zip portátil).
Source: "{#SrcDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Icons]
Name: "{group}\Hacker Browser"; Filename: "{app}\chrome.exe"
Name: "{group}\{cm:UninstallProgram,Hacker Browser}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Hacker Browser"; Filename: "{app}\chrome.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\chrome.exe"; Description: "{cm:LaunchProgram,Hacker Browser}"; Flags: nowait postinstall skipifsilent
