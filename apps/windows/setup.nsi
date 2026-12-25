; The Windows installer. Installs for one person, so it never asks for an administrator.
; makensis -DVERSION=2.4 -DEXE=<path of DiscScope.exe> -DOUT=<installer to make> setup.nsi
Unicode true
Target amd64-unicode
SetCompressor /SOLID lzma
RequestExecutionLevel user
!include MUI2.nsh
!include FileFunc.nsh
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\DiscScope"
Name "DiscScope"
OutFile "${OUT}"
InstallDir "$LOCALAPPDATA\Programs\DiscScope"
InstallDirRegKey HKCU "${KEY}" "InstallLocation"
BrandingText "DiscScope ${VERSION}"
VIProductVersion "${VERSION}.0.0"
VIAddVersionKey ProductName "DiscScope"
VIAddVersionKey FileDescription "DiscScope Setup"
VIAddVersionKey FileVersion "${VERSION}"
VIAddVersionKey ProductVersion "${VERSION}"
VIAddVersionKey LegalCopyright "Free fan project"
!define MUI_ICON "..\..\src\app.ico"
!define MUI_UNICON "..\..\src\app.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "side.bmp"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "top.bmp"
!define MUI_HEADERIMAGE_BITMAP_STRETCH AspectFitHeight
!define MUI_WELCOMEPAGE_TITLE "Install DiscScope ${VERSION}"
!define MUI_WELCOMEPAGE_TEXT "This puts DiscScope on your computer and adds it to the Start menu and the desktop.$\r$\n$\r$\nThe visuals flash quickly with bright colors. Don't use them if flashing lights can affect you."
!define MUI_FINISHPAGE_TITLE "DiscScope is installed"
!define MUI_FINISHPAGE_TEXT "Put in an audio CD, or add songs from the File menu. Press Alt+3 for the visuals."
!define MUI_FINISHPAGE_RUN "$INSTDIR\DiscScope.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Open DiscScope now"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

; An open DiscScope can't be replaced, so ask for it to be closed first.
!macro WaitClosed
  retry:
  ClearErrors
  Delete "$INSTDIR\DiscScope.exe"
  IfErrors 0 closed
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "DiscScope is open. Close it, then click Retry." /SD IDCANCEL IDRETRY retry
    Abort
  closed:
!macroend

Section
  !insertmacro WaitClosed
  SetOutPath "$INSTDIR"
  File "/oname=DiscScope.exe" "${EXE}"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\DiscScope.lnk" "$INSTDIR\DiscScope.exe"
  CreateShortcut "$DESKTOP\DiscScope.lnk" "$INSTDIR\DiscScope.exe"
  WriteRegStr HKCU "${KEY}" "DisplayName" "DiscScope"
  WriteRegStr HKCU "${KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${KEY}" "DisplayIcon" "$INSTDIR\DiscScope.exe"
  WriteRegStr HKCU "${KEY}" "Publisher" "JUSTJINX-afk"
  WriteRegStr HKCU "${KEY}" "URLInfoAbout" "https://justjinx-afk.github.io/discscope/"
  WriteRegStr HKCU "${KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKCU "${KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${KEY}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  WriteRegDWORD HKCU "${KEY}" "EstimatedSize" $0
SectionEnd

; Takes out only what the installer put in. Songs are never touched.
Section Uninstall
  !insertmacro WaitClosed
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\DiscScope.lnk"
  Delete "$DESKTOP\DiscScope.lnk"
  DeleteRegKey HKCU "${KEY}"
SectionEnd
