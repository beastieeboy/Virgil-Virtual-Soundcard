; NSIS installer for the Audio Kolektyw virtual soundcard (Windows x64).
; Built by packaging/windows/build-installer.sh (or makensis directly):
;   makensis -DVERSION=0.1.0 -DBIN_DIR=<dir with virgild.exe, VirgilAsio.dll, ...>
;            -DSRC_DIR=<repo root> -DOUT_FILE=<setup.exe> virgil.nsi

Target amd64-unicode   ; native 64-bit installer (Audio Kolektyw is x64-only)
SetCompressor /SOLID lzma

!ifndef VERSION
  !error "pass -DVERSION=x.y.z"
!endif
!ifndef BIN_DIR
  !error "pass -DBIN_DIR=<build output>"
!endif
!ifndef SRC_DIR
  !define SRC_DIR "..\.."
!endif
!ifndef OUT_FILE
  !define OUT_FILE "AudioKolektyw-${VERSION}-win64-setup.exe"
!endif

!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"

!define PRODUCT "Audio Kolektyw Virtual Soundcard"
!define SERVICE "AudioKolektyw"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\AudioKolektyw"
!define FIREWALL_RULE "Audio Kolektyw Virtual Soundcard (Dante)"

Name "${PRODUCT}"
OutFile "${OUT_FILE}"
InstallDir "$PROGRAMFILES64\AudioKolektyw"
InstallDirRegKey HKLM "${UNINST_KEY}" "InstallLocation"
RequestExecutionLevel admin
BrandingText "${PRODUCT} ${VERSION}"

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${PRODUCT}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "FileDescription" "${PRODUCT} installer"
VIAddVersionKey "LegalCopyright" "Audio Kolektyw"

!define MUI_ABORTWARNING
!define MUI_ICON "${SRC_DIR}\branding\virgil.ico"
!define MUI_UNICON "${SRC_DIR}\branding\virgil.ico"
!define MUI_WELCOMEPAGE_TEXT "This installs Audio Kolektyw Controller (based on Virgil Virtual Soundcard and Inferno):$\r$\n$\r$\n\
  - virgild, a background service that appears in Dante Controller as an audio device \
(independent; built on the open-source Inferno project)$\r$\n\
  - an ASIO driver named $\"Audio Kolektyw$\" for your DAW$\r$\n$\r$\n\
After installing, open Audio Kolektyw Controller (Start menu or desktop) to pick the \
network interface.$\r$\n$\r$\n\
Audio Kolektyw is not affiliated with or endorsed by Audinate. Dante is a registered \
trademark of Audinate Pty Ltd. ASIO is a trademark and software of Steinberg \
Media Technologies GmbH."
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\README.md"
!define MUI_FINISHPAGE_SHOWREADME_TEXT "Open the README"
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Open Audio Kolektyw Controller (it also lives in the notification area)"
!define MUI_FINISHPAGE_RUN_FUNCTION OpenControl

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Var ConfDir

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "${PRODUCT} requires 64-bit Windows."
    Abort
  ${EndIf}
  SetRegView 64
  SetShellVarContext all
FunctionEnd

Function un.onInit
  SetRegView 64
  SetShellVarContext all
FunctionEnd

Function OpenControl
  ; Through Explorer, so the tray app runs as the signed-in user rather than
  ; with the installer's administrator rights (its settings go to that user).
  Exec '"$WINDIR\explorer.exe" "$INSTDIR\virgil-control.exe"'
FunctionEnd

;; Stop the service and wait (up to ~20 s) until it has really exited, so its
;; files can be replaced or deleted. Falls back to killing the process.
!macro StopService UN
Function ${UN}StopService
  nsExec::Exec '"$SYSDIR\sc.exe" query ${SERVICE}'
  Pop $0
  ${If} $0 != 0
    Return  ; not installed
  ${EndIf}
  nsExec::Exec '"$SYSDIR\sc.exe" stop ${SERVICE}'
  Pop $0
  StrCpy $1 0
  ${Do}
    nsExec::Exec '"$SYSDIR\cmd.exe" /c ""$SYSDIR\sc.exe" query ${SERVICE} | "$SYSDIR\find.exe" "STOPPED""'
    Pop $0
    ${If} $0 == 0
      ${Break}
    ${EndIf}
    Sleep 500
    IntOp $1 $1 + 1
  ${LoopUntil} $1 >= 40
  nsExec::Exec '"$SYSDIR\taskkill.exe" /F /IM virgild.exe'
  Pop $0
  Sleep 500
FunctionEnd
!macroend
!insertmacro StopService ""
!insertmacro StopService "un."

Section "Audio Kolektyw" SecMain
  SectionIn RO
  StrCpy $ConfDir "$APPDATA\AudioKolektyw"

  Call StopService
  ; Audio Kolektyw Controller (tray) keeps its .exe open: close it while files change.
  nsExec::Exec '"$SYSDIR\taskkill.exe" /F /IM virgil-control.exe'
  Pop $0

  SetOutPath "$INSTDIR"
  File "${BIN_DIR}\virgild.exe"
  ; A running DAW keeps the ASIO driver loaded, which blocks overwriting it.
  ; Windows does allow renaming a loaded DLL: move it aside so the new one
  ; can be written; the old copy is deleted now or after the next reboot.
  ${If} ${FileExists} "$INSTDIR\VirgilAsio.dll"
    Delete "$INSTDIR\VirgilAsio.dll.old"
    Rename "$INSTDIR\VirgilAsio.dll" "$INSTDIR\VirgilAsio.dll.old"
    Delete /REBOOTOK "$INSTDIR\VirgilAsio.dll.old"
  ${EndIf}
  File "${BIN_DIR}\VirgilAsio.dll"
  File "${BIN_DIR}\virgil-latency-probe.exe"
  File "${BIN_DIR}\virgil-control.exe"
  File "${SRC_DIR}\README.md"
  File "${SRC_DIR}\LICENSE"
  File "${SRC_DIR}\NOTICE.md"
  File "${SRC_DIR}\config\virgil.conf.example"
  File "${SRC_DIR}\packaging\windows\restart-virgil.cmd"

  ; Configuration: keep an existing (user-edited) file on upgrade.
  CreateDirectory "$ConfDir"
  ${IfNot} ${FileExists} "$ConfDir\virgil.conf"
    SetOutPath "$ConfDir"
    File "/oname=virgil.conf" "${SRC_DIR}\packaging\virgil.conf"
  ${EndIf}
  ; Let local users edit the configuration without elevation.
  ; Users may edit the configuration; inherited by files the service writes
  ; later (saving from Audio Kolektyw Controller replaces the file).
  nsExec::Exec '"$SYSDIR\icacls.exe" "$ConfDir" /grant *S-1-5-32-545:(OI)(CI)M'
  Pop $0
  nsExec::Exec '"$SYSDIR\icacls.exe" "$ConfDir\virgil.conf" /grant *S-1-5-32-545:M'
  Pop $0

  ; ASIO driver (64-bit regsvr32).
  ${DisableX64FSRedirection}
  ExecWait '"$SYSDIR\regsvr32.exe" /s "$INSTDIR\VirgilAsio.dll"' $0
  ${EnableX64FSRedirection}
  ${If} $0 != 0
    DetailPrint "regsvr32 failed ($0): ASIO driver not registered"
  ${EndIf}

  ; Service: auto start, restart on failure, logs next to the config.
  nsExec::Exec '"$SYSDIR\sc.exe" query ${SERVICE}'
  Pop $0
  ${If} $0 == 0
    nsExec::ExecToLog '"$SYSDIR\sc.exe" config ${SERVICE} binPath= "\"$INSTDIR\virgild.exe\" --service --log \"$ConfDir\virgild.log\"" start= auto'
  ${Else}
    nsExec::ExecToLog '"$SYSDIR\sc.exe" create ${SERVICE} binPath= "\"$INSTDIR\virgild.exe\" --service --log \"$ConfDir\virgild.log\"" start= auto DisplayName= "${PRODUCT}"'
  ${EndIf}
  Pop $0
  nsExec::Exec '"$SYSDIR\sc.exe" description ${SERVICE} "Dante network audio engine for the Audio Kolektyw virtual soundcard (ASIO)."'
  Pop $0
  nsExec::Exec '"$SYSDIR\sc.exe" failure ${SERVICE} reset= 86400 actions= restart/2000/restart/5000/restart/30000'
  Pop $0

  ; Firewall: Dante audio, control (4440/4455/8700/8800, or 24440-24443 when
  ; ports = auto moves them), PTP (319/320) and mDNS (5353) arrive
  ; unsolicited. The rules allow virgild.exe on any port, so both work.
  nsExec::Exec '"$SYSDIR\netsh.exe" advfirewall firewall delete rule name="${FIREWALL_RULE}"'
  Pop $0
  nsExec::Exec '"$SYSDIR\netsh.exe" advfirewall firewall add rule name="${FIREWALL_RULE}" dir=in action=allow program="$INSTDIR\virgild.exe" protocol=udp enable=yes profile=any'
  Pop $0
  nsExec::Exec '"$SYSDIR\netsh.exe" advfirewall firewall add rule name="${FIREWALL_RULE}" dir=in action=allow program="$INSTDIR\virgild.exe" protocol=tcp enable=yes profile=any'
  Pop $0

  nsExec::ExecToLog '"$SYSDIR\sc.exe" start ${SERVICE}'
  Pop $0

  ; Start menu.
  CreateDirectory "$SMPROGRAMS\AudioKolektyw"
  CreateShortcut "$SMPROGRAMS\AudioKolektyw\Audio Kolektyw Controller.lnk" "$INSTDIR\virgil-control.exe"
  CreateShortcut "$DESKTOP\Audio Kolektyw Controller.lnk" "$INSTDIR\virgil-control.exe"
  CreateShortcut "$SMPROGRAMS\AudioKolektyw\Edit configuration.lnk" "$WINDIR\notepad.exe" '"$ConfDir\virgil.conf"'
  CreateShortcut "$SMPROGRAMS\AudioKolektyw\Restart Audio Kolektyw service.lnk" "$INSTDIR\restart-virgil.cmd"
  CreateShortcut "$SMPROGRAMS\AudioKolektyw\AudioKolektyw status.lnk" "$SYSDIR\cmd.exe" '/k ""$INSTDIR\virgild.exe" --status"'
  CreateShortcut "$SMPROGRAMS\AudioKolektyw\Log file.lnk" "$WINDIR\notepad.exe" '"$ConfDir\virgild.log"'
  CreateShortcut "$SMPROGRAMS\AudioKolektyw\README.lnk" "$INSTDIR\README.md"
  CreateShortcut "$SMPROGRAMS\AudioKolektyw\Uninstall.lnk" "$INSTDIR\uninstall.exe"

  ; Add/Remove Programs.
  WriteUninstaller "$INSTDIR\uninstall.exe"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "${PRODUCT}"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "Audio Kolektyw"
  WriteRegStr HKLM "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\virgild.exe"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKLM "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "EstimatedSize" 4096
SectionEnd

Section "Uninstall"
  Call un.StopService
  nsExec::Exec '"$SYSDIR\taskkill.exe" /F /IM virgil-control.exe'
  Pop $0
  ; "Start with Windows" is a per-user HKCU Run value written by Audio Kolektyw
  ; Control (HKLM Run is not used; removed too in case it was added by hand).
  ; Only the uninstalling user's value can be removed here; other users keep
  ; a Run value pointing at the deleted virgil-control.exe, which Windows
  ; skips at sign-in.
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "Audio Kolektyw Controller"
  DeleteRegValue HKLM "Software\Microsoft\Windows\CurrentVersion\Run" "Audio Kolektyw Controller"
  DeleteRegKey HKCU "Software\AudioKolektyw"
  nsExec::Exec '"$SYSDIR\sc.exe" delete ${SERVICE}'
  Pop $0

  ${DisableX64FSRedirection}
  ExecWait '"$SYSDIR\regsvr32.exe" /u /s "$INSTDIR\VirgilAsio.dll"'
  ${EnableX64FSRedirection}

  nsExec::Exec '"$SYSDIR\netsh.exe" advfirewall firewall delete rule name="${FIREWALL_RULE}"'
  Pop $0

  Delete /REBOOTOK "$INSTDIR\virgild.exe"
  Delete /REBOOTOK "$INSTDIR\VirgilAsio.dll"
  Delete /REBOOTOK "$INSTDIR\VirgilAsio.dll.old"
  Delete /REBOOTOK "$INSTDIR\virgil-latency-probe.exe"
  Delete /REBOOTOK "$INSTDIR\virgil-control.exe"
  Delete "$DESKTOP\Audio Kolektyw Controller.lnk"
  Delete /REBOOTOK "$INSTDIR\README.md"
  Delete /REBOOTOK "$INSTDIR\LICENSE"
  Delete /REBOOTOK "$INSTDIR\NOTICE.md"
  Delete /REBOOTOK "$INSTDIR\virgil.conf.example"
  Delete /REBOOTOK "$INSTDIR\restart-virgil.cmd"
  Delete /REBOOTOK "$INSTDIR\uninstall.exe"
  RMDir /REBOOTOK "$INSTDIR"
  RMDir /r "$SMPROGRAMS\AudioKolektyw"
  DeleteRegKey HKLM "${UNINST_KEY}"
  ; The configuration and log in ProgramData\AudioKolektyw are kept on purpose.
SectionEnd
