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

!insertmacro MUI_PAGE_LICENSE "${LICENSE}"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "This build requires 64-bit Windows."
    Abort
  ${EndIf}
FunctionEnd

Section "Fldigi + DeepCW"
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
  CreateDirectory "$SMPROGRAMS\Fldigi-DeepCW"
  CreateShortCut "$SMPROGRAMS\Fldigi-DeepCW\Fldigi (DeepCW).lnk" "$INSTDIR\fldigi.exe"
  CreateShortCut "$SMPROGRAMS\Fldigi-DeepCW\Uninstall.lnk" "$INSTDIR\uninstall.exe"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "Fldigi ${VERSION} + DeepCW"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" "$INSTDIR\uninstall.exe"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
SectionEnd

Section "Uninstall"
  Delete "$INSTDIR\fldigi.exe"
  Delete "$INSTDIR\flarq.exe"
  RMDir /r "$INSTDIR\deepcw"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Fldigi-DeepCW\*.lnk"
  RMDir "$SMPROGRAMS\Fldigi-DeepCW"
  DeleteRegKey HKLM "${UNINST_KEY}"
SectionEnd
