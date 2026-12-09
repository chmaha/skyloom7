; Skyloom 7 Windows installer (NSIS 3)
; Copyright (C) 2026 chmaha, GPL-3.0-or-later

Unicode true
!include "MUI2.nsh"
!include "x64.nsh"

!ifndef VERSION
  !define VERSION "1.0.0"
!endif
!ifndef STAGE
  !error "STAGE must point at the staged files"
!endif
!ifndef OUTFILE
  !define OUTFILE "Skyloom7-${VERSION}-windows-x64.exe"
!endif

Name "Skyloom 7 ${VERSION}"
OutFile "${OUTFILE}"
InstallDir "$COMMONFILES64\VST3"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
ShowInstDetails show
BrandingText "Skyloom 7 ${VERSION}"

!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Skyloom 7"
!define DATA_DIR "$COMMONPROGRAMDATA\Skyloom 7"

!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_LICENSE "${STAGE}\LICENSE.txt"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "Skyloom 7 needs 64-bit Windows."
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

Function un.onInit
  SetRegView 64
FunctionEnd

Section "VST3 plug-in" SecVST3
  SetOutPath "$COMMONFILES64\VST3"
  File /r "${STAGE}\Skyloom 7.vst3"
SectionEnd

Section "CLAP plug-in" SecCLAP
  SetOutPath "$COMMONFILES64\CLAP"
  File "${STAGE}\Skyloom 7.clap"
SectionEnd

Section "-Impulse responses and documents" SecData
  SetShellVarContext all
  SetOutPath "${DATA_DIR}"
  File "${STAGE}\Skyloom7.irpack"
  File "${STAGE}\LICENSE.txt"
  File "${STAGE}\THIRD_PARTY_NOTICES.md"
  File "${STAGE}\Samplicity README.txt"
  File /nonfatal "${STAGE}\Skyloom 7 Manual.pdf"
  WriteUninstaller "${DATA_DIR}\Uninstall Skyloom 7.exe"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "Skyloom 7"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "chmaha"
  WriteRegStr HKLM "${UNINST_KEY}" "URLInfoAbout" "https://chmaha.github.io/skyloom7/"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"${DATA_DIR}\Uninstall Skyloom 7.exe"'
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecVST3} "Skyloom 7.vst3 in Common Files\VST3"
  !insertmacro MUI_DESCRIPTION_TEXT ${SecCLAP} "Skyloom 7.clap in Common Files\CLAP"
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  SetShellVarContext all
  RMDir /r "$COMMONFILES64\VST3\Skyloom 7.vst3"
  Delete "$COMMONFILES64\CLAP\Skyloom 7.clap"
  Delete "${DATA_DIR}\Skyloom7.irpack"
  Delete "${DATA_DIR}\LICENSE.txt"
  Delete "${DATA_DIR}\THIRD_PARTY_NOTICES.md"
  Delete "${DATA_DIR}\Samplicity README.txt"
  Delete "${DATA_DIR}\Skyloom 7 Manual.pdf"
  Delete "${DATA_DIR}\Uninstall Skyloom 7.exe"
  RMDir "${DATA_DIR}"
  DeleteRegKey HKLM "${UNINST_KEY}"
SectionEnd
