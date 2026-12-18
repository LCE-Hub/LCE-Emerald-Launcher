Unicode true
ManifestDPIAware true
!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"
!ifndef APP_NAME
!define APP_NAME "Emerald Legacy Launcher"
!endif
!ifndef APP_VERSION
!define APP_VERSION "0.0.0"
!endif
!ifndef APP_PUBLISHER
!define APP_PUBLISHER "LCE-Hub"
!endif
!ifndef APP_HOMEPAGE
!define APP_HOMEPAGE "https://lcehub.org"
!endif
!ifndef APP_EXE
!define APP_EXE "emerald-legacy-launcher.exe"
!endif
!ifndef APP_ID
!define APP_ID "com.emerald.legacy"
!endif
!ifndef APP_DIR
!define APP_DIR "dist"
!endif
!ifndef OUT_FILE
!define OUT_FILE "Emerald.Legacy.Launcher_${APP_VERSION}_x64-setup.exe"
!endif
!ifndef APP_SCHEME_1
!define APP_SCHEME_1 "emerald"
!endif
!ifndef APP_SCHEME_2
!define APP_SCHEME_2 "emeraldlauncher"
!endif
!ifndef APP_SCHEME_3
!define APP_SCHEME_3 "discord-1482504445152460871"
!endif
!define APP_UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP_ID}"
Var PreviousInstallDir
Var DeepLinkCommand
!macro RegisterDeepLink SCHEME
  WriteRegStr HKCU "Software\Classes\${SCHEME}" "URL Protocol" ""
  WriteRegStr HKCU "Software\Classes\${SCHEME}" "" "URL:${APP_NAME} protocol"
  WriteRegStr HKCU "Software\Classes\${SCHEME}\DefaultIcon" "" "$\"$INSTDIR\${APP_EXE}$\",0"
  WriteRegStr HKCU "Software\Classes\${SCHEME}\shell\open\command" "" "$\"$INSTDIR\${APP_EXE}$\" $\"%1$\""
!macroend
!macro UnregisterDeepLink SCHEME
  ReadRegStr $DeepLinkCommand HKCU "Software\Classes\${SCHEME}\shell\open\command" ""
  ${If} $DeepLinkCommand == "$\"$INSTDIR\${APP_EXE}$\" $\"%1$\""
    DeleteRegKey HKCU "Software\Classes\${SCHEME}"
  ${EndIf}
!macroend
Name "${APP_NAME}"
OutFile "${OUT_FILE}"
InstallDir "$LOCALAPPDATA\${APP_NAME}"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ABORTWARNING
!ifdef APP_ICON
!define MUI_ICON "${APP_ICON}"
!define MUI_UNICON "${APP_ICON}"
!endif
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
Function .onInit
  StrCpy $PreviousInstallDir ""
  ReadRegStr $PreviousInstallDir HKCU "Software\${APP_NAME}" "InstallDir"
  ${If} $PreviousInstallDir == ""
    ReadRegStr $PreviousInstallDir HKCU "${APP_UNINST_KEY}" "InstallLocation"
  ${EndIf}
  ${If} $PreviousInstallDir == ""
    ReadRegStr $PreviousInstallDir HKLM "${APP_UNINST_KEY}" "InstallLocation"
  ${EndIf}
  ${If} $PreviousInstallDir == ""
    ReadRegStr $PreviousInstallDir HKCU "${APP_UNINST_KEY}" "UninstallString"
    ${If} $PreviousInstallDir != ""
      StrCpy $1 $PreviousInstallDir 1
      ${If} $1 == "$\""
        StrCpy $PreviousInstallDir $PreviousInstallDir -1 1
      ${EndIf}
      ${GetParent} "$PreviousInstallDir" $PreviousInstallDir
    ${EndIf}
  ${EndIf}
  ${If} $PreviousInstallDir != ""
    ${If} $INSTDIR == "$LOCALAPPDATA\${APP_NAME}"
      StrCpy $INSTDIR $PreviousInstallDir
    ${EndIf}
  ${EndIf}
FunctionEnd
Section "Install"
  SetOutPath "$INSTDIR"
  File /r "${APP_DIR}\*"
  CreateShortcut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}"
  CreateDirectory "$SMPROGRAMS\${APP_NAME}"
  CreateShortcut "$SMPROGRAMS\${APP_NAME}\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  WriteRegStr HKCU "Software\${APP_NAME}" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "${APP_UNINST_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKCU "${APP_UNINST_KEY}" "DisplayIcon" "$INSTDIR\${APP_EXE}"
  WriteRegStr HKCU "${APP_UNINST_KEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKCU "${APP_UNINST_KEY}" "Publisher" "${APP_PUBLISHER}"
  WriteRegStr HKCU "${APP_UNINST_KEY}" "URLInfoAbout" "${APP_HOMEPAGE}"
  WriteRegStr HKCU "${APP_UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${APP_UNINST_KEY}" "UninstallString" "$INSTDIR\uninstall.exe"
  WriteRegDWORD HKCU "${APP_UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${APP_UNINST_KEY}" "NoRepair" 1
  !insertmacro RegisterDeepLink "${APP_SCHEME_1}"
  !insertmacro RegisterDeepLink "${APP_SCHEME_2}"
  !insertmacro RegisterDeepLink "${APP_SCHEME_3}"
SectionEnd
Section "Uninstall"
  Delete "$DESKTOP\${APP_NAME}.lnk"
  Delete "$SMPROGRAMS\${APP_NAME}\${APP_NAME}.lnk"
  RMDir "$SMPROGRAMS\${APP_NAME}"
  !insertmacro UnregisterDeepLink "${APP_SCHEME_1}"
  !insertmacro UnregisterDeepLink "${APP_SCHEME_2}"
  !insertmacro UnregisterDeepLink "${APP_SCHEME_3}"
  RMDir /r "$INSTDIR"
  DeleteRegKey HKCU "${APP_UNINST_KEY}"
  DeleteRegKey HKCU "Software\${APP_NAME}"
SectionEnd
