; NSIS installer: Fldigi + DeepCW neural CW decoder
; Build: makensis -DVERSION=4.1.23 -DEXE=fldigi.exe -DFLARQ=flarq.exe -DDEEPCW_DIR=<dir with model.onnx, model.onnx.json, onnxruntime.dll> -DOUT=installer.exe fldigi-deepcw.nsi
Unicode True
SetCompressor /SOLID lzma
!include MUI2.nsh
!include x64.nsh

Name "Fldigi ${VERSION} + DeepCW"
OutFile "${OUT}"
InstallDir "$PROGRAMFILES64\Fldigi-${VERSION}-DeepCW"
RequestExecutionLevel admin
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Fldigi-DeepCW"

!define MUI_COMPONENTSPAGE_SMALLDESC
!insertmacro MUI_PAGE_LICENSE "${LICENSE}"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  SetShellVarContext all		; Start Menu and Desktop shortcuts for all users (the installer runs elevated)
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "This build requires 64-bit Windows."
    Abort
  ${EndIf}
FunctionEnd

Section "Fldigi + DeepCW (required)" SecMain
  SectionIn RO
  SetOutPath "$INSTDIR"
  File "${EXE}"
  File "${FLARQ}"
  SetOutPath "$INSTDIR\deepcw"
  File "${DEEPCW_DIR}\model.onnx"
  File "${DEEPCW_DIR}\model.onnx.json"
  File "${DEEPCW_DIR}\onnxruntime.dll"
  File "${DEEPCW_DIR}\onnxruntime_providers_shared.dll"
  File "${DEEPCW_DIR}\LICENSE-deepcw.txt"
  File "${DEEPCW_DIR}\LICENSE-onnxruntime.txt"
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "Fldigi ${VERSION} + DeepCW"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" "$INSTDIR\uninstall.exe"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
SectionEnd

Section "Start Menu shortcuts" SecStart
  SetOutPath "$INSTDIR"
  CreateDirectory "$SMPROGRAMS\Fldigi-DeepCW"
  CreateShortCut "$SMPROGRAMS\Fldigi-DeepCW\Fldigi (DeepCW).lnk" "$INSTDIR\fldigi.exe" "" "$INSTDIR\fldigi.exe" 0
  CreateShortCut "$SMPROGRAMS\Fldigi-DeepCW\Uninstall Fldigi (DeepCW).lnk" "$INSTDIR\uninstall.exe"
SectionEnd

Section "Desktop shortcut" SecDesktop
  SetOutPath "$INSTDIR"
  CreateShortCut "$DESKTOP\Fldigi (DeepCW).lnk" "$INSTDIR\fldigi.exe" "" "$INSTDIR\fldigi.exe" 0
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMain} "Fldigi with the DeepCW neural CW decoder (program files, model and ONNX Runtime)."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecStart} "Fldigi (DeepCW) and Uninstall entries in the Start Menu."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "A Fldigi (DeepCW) icon on the desktop."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Function un.onInit
  SetShellVarContext all
FunctionEnd

Section "Uninstall"
  Delete "$DESKTOP\Fldigi (DeepCW).lnk"
  Delete "$INSTDIR\fldigi.exe"
  Delete "$INSTDIR\flarq.exe"
  RMDir /r "$INSTDIR\deepcw"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Fldigi-DeepCW\*.lnk"
  RMDir "$SMPROGRAMS\Fldigi-DeepCW"
  DeleteRegKey HKLM "${UNINST_KEY}"
SectionEnd
