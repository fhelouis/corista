; FCP CORISTA - setup per Windows (NSIS, compilato sul Mac con makensis), 09/12/2026. AGPL-3.0-only
; - app autonoma in C:\Program Files\FCP CORISTA\app, con i collegamenti e l'apertura dei file .corista;
; - plugin VST3 nella cartella comune C:\Program Files\Common Files\VST3 (tutte le DAW la controllano);
; - README, LEGGIMI, LICENSE e l'installer di FCP Factory in C:\Program Files\FCP CORISTA, con il disinstallatore;
; - alla fine propone FCP Factory (niente domanda nelle installazioni silenziose).
; makensis -DVERSION=1.0.0 -DSRC=<cartella con app, corista.ico, FCP CORISTA.vst3, i txt e FCP-Factory-win-setup.exe> -DOUT=<setup.exe> corista-setup.nsi
Unicode true
SetCompressor /SOLID lzma
!include "MUI2.nsh"
!include "x64.nsh"
Name "FCP CORISTA ${VERSION}"
OutFile "${OUT}"
InstallDir "$PROGRAMFILES64\FCP CORISTA"
RequestExecutionLevel admin
BrandingText "Feliciano Chiriaco Plugins"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "FCP CORISTA"
VIAddVersionKey "CompanyName" "Feliciano Chiriaco Plugins"
VIAddVersionKey "FileDescription" "FCP CORISTA setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "(c) 2026 Feliciano Chiriaco Plugins - AGPL-3.0-only"
!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_LICENSE "${SRC}\README - License and privacy.txt"
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Italian"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "FCP CORISTA needs 64-bit Windows 10 or 11. / FCP CORISTA richiede Windows 10 o 11 a 64 bit."
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

Section "FCP CORISTA"
  SetShellVarContext all
  SetOutPath "$INSTDIR"
  File "${SRC}\README - License and privacy.txt"
  File "${SRC}\LEGGIMI - Licenza e privacy.txt"
  File "${SRC}\LICENSE.txt"
  File "${SRC}\FCP-Factory-win-setup.exe"
  File "${SRC}\corista.ico"
  RMDir /r "$INSTDIR\app"
  File /r "${SRC}\app"
  CreateShortcut "$SMPROGRAMS\FCP CORISTA.lnk" "$INSTDIR\app\FCP CORISTA.exe" "" "$INSTDIR\corista.ico"
  CreateShortcut "$DESKTOP\FCP CORISTA.lnk" "$INSTDIR\app\FCP CORISTA.exe" "" "$INSTDIR\corista.ico"
  WriteRegStr HKLM "Software\Classes\.corista" "" "FCP.CORISTA.Session"
  WriteRegStr HKLM "Software\Classes\FCP.CORISTA.Session" "" "CORISTA session"
  WriteRegStr HKLM "Software\Classes\FCP.CORISTA.Session\DefaultIcon" "" "$INSTDIR\corista.ico"
  WriteRegStr HKLM "Software\Classes\FCP.CORISTA.Session\shell\open\command" "" '"$INSTDIR\app\FCP CORISTA.exe" "%1"'
  CreateDirectory "$COMMONFILES64\VST3"
  RMDir /r "$COMMONFILES64\VST3\FCP CORISTA.vst3"
  SetOutPath "$COMMONFILES64\VST3"
  File /r "${SRC}\FCP CORISTA.vst3"
  WriteUninstaller "$INSTDIR\Uninstall FCP CORISTA.exe"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FCP CORISTA" "DisplayName" "FCP CORISTA"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FCP CORISTA" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FCP CORISTA" "Publisher" "Feliciano Chiriaco Plugins"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FCP CORISTA" "URLInfoAbout" "https://felicianochiriaco.it/software-corista.html"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FCP CORISTA" "UninstallString" '"$INSTDIR\Uninstall FCP CORISTA.exe"'
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FCP CORISTA" "NoModify" 1
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FCP CORISTA" "NoRepair" 1
  IfSilent done
  MessageBox MB_YESNO|MB_ICONQUESTION "Install FCP Factory too? It is the free app to download and update all FCP software, manuals, patches and tutorials.$\r$\n$\r$\nInstallare anche FCP Factory? È l'app gratuita per scaricare e aggiornare tutti i software FCP, i manuali, le patch e i tutorial." IDNO done
  Exec '"$INSTDIR\FCP-Factory-win-setup.exe"'
  done:
SectionEnd

Section "Uninstall"
  SetShellVarContext all
  SetRegView 64
  RMDir /r "$COMMONFILES64\VST3\FCP CORISTA.vst3"
  RMDir /r "$INSTDIR\app"
  Delete "$INSTDIR\corista.ico"
  Delete "$SMPROGRAMS\FCP CORISTA.lnk"
  Delete "$DESKTOP\FCP CORISTA.lnk"
  DeleteRegKey HKLM "Software\Classes\.corista"
  DeleteRegKey HKLM "Software\Classes\FCP.CORISTA.Session"
  Delete "$INSTDIR\README - License and privacy.txt"
  Delete "$INSTDIR\LEGGIMI - Licenza e privacy.txt"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\FCP-Factory-win-setup.exe"
  Delete "$INSTDIR\Uninstall FCP CORISTA.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\FCP CORISTA"
SectionEnd
