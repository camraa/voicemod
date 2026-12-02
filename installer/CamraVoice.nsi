; Camra Voice - installateur
; - installe l'app (Program Files), raccourcis, désinstallation dans « Applications »
; - télécharge VB-Cable depuis le site officiel vb-audio.com et l'installe (pas redistribué : licence VB-Audio)
; - remet ensuite la sortie et le micro par défaut du client (VB-Cable les remplace à l'installation)
Target amd64-unicode
SetCompressor /SOLID lzma
ManifestDPIAware true

!define APPNAME   "Camra Voice"
!define APPKEY    "CamraVoice"
!define EXENAME   "Camra Voice.exe"
!define VERSION   "1.3.0"
!define PUBLISHER "Camra"
!define WEBSITE   "https://camra.fr"
!define CABLE_PACK "45"   ; dernière version connue ; vbcable.ps1 prend la plus récente publiée sur vb-audio.com
!define CABLE_PAGE "https://vb-audio.com/Cable/"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APPKEY}"

!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"

Name "${APPNAME}"
OutFile "..\out\Camra Voice Setup.exe"
InstallDir "$PROGRAMFILES64\${APPNAME}"
InstallDirRegKey HKLM "${UNINST_KEY}" "InstallLocation"
RequestExecutionLevel admin
BrandingText "${APPNAME} ${VERSION}"

VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=1036 "ProductName" "${APPNAME}"
VIAddVersionKey /LANG=1036 "FileDescription" "Installation de ${APPNAME}"
VIAddVersionKey /LANG=1036 "CompanyName" "${PUBLISHER}"
VIAddVersionKey /LANG=1036 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=1036 "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=1036 "LegalCopyright" "${PUBLISHER}"

!define MUI_ICON "..\src\app.ico"
!define MUI_UNICON "..\src\app.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEFINISHPAGE_BITMAP "voice_side.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "voice_side.bmp"
!define MUI_COMPONENTSPAGE_SMALLDESC
!define MUI_WELCOMEPAGE_TITLE "Bienvenue dans l'installation de ${APPNAME}"
!define MUI_WELCOMEPAGE_TEXT "${APPNAME} modifie ta voix en direct dans tes jeux et sur Discord, diffuse la musique d'un programme dans ton micro et joue tes sons avec des raccourcis.$\r$\n$\r$\nL'installation ajoute aussi VB-Cable (gratuit, téléchargé depuis vb-audio.com) : c'est le câble audio virtuel qui permet aux jeux de recevoir ta voix modifiée.$\r$\n$\r$\nUne connexion Internet est nécessaire pour VB-Cable."
!define MUI_FINISHPAGE_TITLE "${APPNAME} est installé"
!define MUI_FINISHPAGE_TEXT "Dernière étape, dans ton jeu ou sur Discord : choisis « CABLE Output (VB-Audio Virtual Cable) » comme micro (périphérique d'entrée).$\r$\n$\r$\nSi le son ne passe pas tout de suite, redémarre le PC une fois."
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Lancer ${APPNAME}"
!define MUI_FINISHPAGE_RUN_FUNCTION LaunchApp

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "French"

; Lance l'app avec les droits normaux (pas ceux de l'installateur)
Function LaunchApp
  Exec '"$WINDIR\explorer.exe" "$INSTDIR\${EXENAME}"'
FunctionEnd

; Mise à jour lancée depuis l'app (installation silencieuse /S) : on relance l'app à la fin
Function .onInstSuccess
  IfSilent 0 +2
  Call LaunchApp
FunctionEnd

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "${APPNAME} nécessite Windows 10 ou 11 en 64 bits." /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

Function un.onInit
  SetRegView 64
FunctionEnd

; $0 = 1 si VB-Cable est déjà installé
Function CableInstalled
  StrCpy $0 0
  ${DisableX64FSRedirection}
  IfFileExists "$WINDIR\System32\drivers\vbaudio_cable64*.sys" 0 +2
    StrCpy $0 1
  ${EnableX64FSRedirection}
FunctionEnd

Section "${APPNAME}" SecApp
  SectionIn RO
  nsExec::Exec 'taskkill /F /IM "${EXENAME}"'
  Pop $1
  Sleep 300
  SetOutPath "$INSTDIR"
  File "..\out\${EXENAME}"
  File "/oname=Licence.txt" "..\LICENSE"
  File "..\THIRD_PARTY_LICENSES.txt"
  WriteUninstaller "$INSTDIR\Desinstaller ${APPNAME}.exe"

  SetShellVarContext all
  CreateShortCut "$SMPROGRAMS\${APPNAME}.lnk" "$INSTDIR\${EXENAME}" "" "$INSTDIR\${EXENAME}" 0

  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "${APPNAME}"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\${EXENAME}"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "${PUBLISHER}"
  WriteRegStr HKLM "${UNINST_KEY}" "URLInfoAbout" "${WEBSITE}"
  WriteRegStr HKLM "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$INSTDIR\Desinstaller ${APPNAME}.exe"'
  WriteRegStr HKLM "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\Desinstaller ${APPNAME}.exe" /S'
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "EstimatedSize" 1300
SectionEnd

Section "Raccourci sur le Bureau" SecDesktop
  SetShellVarContext all
  CreateShortCut "$DESKTOP\${APPNAME}.lnk" "$INSTDIR\${EXENAME}" "" "$INSTDIR\${EXENAME}" 0
SectionEnd

Section "VB-Cable (câble audio virtuel, gratuit)" SecCable
  Call CableInstalled
  ${If} $0 == 1
    DetailPrint "VB-Cable est déjà installé."
    Return
  ${EndIf}

  InitPluginsDir
  ; 1. on note la sortie et le micro par défaut actuels (VB-Cable va les remplacer)
  DetailPrint "Sauvegarde de tes périphériques audio par défaut..."
  ExecWait '"$INSTDIR\${EXENAME}" --save-audio-defaults "$PLUGINSDIR\audio_defaults.txt"' $1

  ; 2. téléchargement depuis le site officiel (dernière version), puis vérification de la signature
  ;    numérique de VB-Audio : un fichier non signé ou modifié n'est jamais lancé
  DetailPrint "Téléchargement de VB-Cable depuis vb-audio.com..."
  SetOutPath "$PLUGINSDIR"
  File "vbcable.ps1"
  SetOutPath "$INSTDIR"
  nsExec::ExecToLog `powershell -NoProfile -ExecutionPolicy Bypass -File "$PLUGINSDIR\vbcable.ps1" -Dest "$PLUGINSDIR\vbcable" -KnownPack ${CABLE_PACK}`
  Pop $1
  ${If} $1 == 3
    DetailPrint "Signature de VB-Cable invalide : installation annulée."
    MessageBox MB_YESNO|MB_ICONSTOP "Le fichier VB-Cable téléchargé n'a pas une signature valide de VB-Audio : par sécurité, il n'a pas été lancé.$\r$\n$\r$\nOuvrir la page de téléchargement officielle pour l'installer à la main ?" /SD IDNO IDNO +2
      ExecShell "open" "${CABLE_PAGE}"
    Return
  ${EndIf}
  ${If} $1 != 0
  ${OrIfNot} ${FileExists} "$PLUGINSDIR\vbcable\VBCABLE_Setup_x64.exe"
    DetailPrint "Téléchargement de VB-Cable impossible."
    MessageBox MB_YESNO|MB_ICONEXCLAMATION "Impossible de télécharger VB-Cable (pas d'Internet ?).$\r$\n$\r$\n${APPNAME} est installé, mais il faut VB-Cable pour que les jeux reçoivent ta voix. Ouvrir la page de téléchargement officielle ?" /SD IDNO IDNO +2
      ExecShell "open" "${CABLE_PAGE}"
    Return
  ${EndIf}

  ; 3. installation silencieuse, sinon fenêtre de VB-Cable (bouton « Install Driver »)
  DetailPrint "Installation de VB-Cable..."
  ExecWait '"$PLUGINSDIR\vbcable\VBCABLE_Setup_x64.exe" -i -h' $1
  Sleep 2000
  Call CableInstalled
  ${If} $0 != 1
    MessageBox MB_OK|MB_ICONINFORMATION "La fenêtre d'installation de VB-Cable va s'ouvrir : clique sur « Install Driver », puis sur OK." /SD IDOK
    ExecWait '"$PLUGINSDIR\vbcable\VBCABLE_Setup_x64.exe"' $1
    Call CableInstalled
  ${EndIf}
  ${If} $0 == 1
    DetailPrint "VB-Cable installé."
  ${Else}
    DetailPrint "VB-Cable n'a pas été installé."
    MessageBox MB_OK|MB_ICONEXCLAMATION "VB-Cable n'a pas été installé. Tu pourras le faire plus tard depuis l'onglet « Audio » de ${APPNAME}." /SD IDOK
  ${EndIf}

  ; 4. on remet la sortie et le micro par défaut d'avant (Windows met parfois quelques secondes à basculer)
  DetailPrint "Restauration de tes périphériques audio par défaut..."
  Sleep 3000
  ExecWait '"$INSTDIR\${EXENAME}" --restore-audio-defaults "$PLUGINSDIR\audio_defaults.txt"' $1
  Sleep 3000
  ExecWait '"$INSTDIR\${EXENAME}" --restore-audio-defaults "$PLUGINSDIR\audio_defaults.txt"' $1
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecApp} "Le logiciel ${APPNAME}."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "Ajoute une icône ${APPNAME} sur le Bureau."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecCable} "Câble audio virtuel gratuit de VB-Audio, téléchargé depuis vb-audio.com. Indispensable pour que les jeux et Discord reçoivent ta voix modifiée."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  nsExec::Exec 'taskkill /F /IM "${EXENAME}"'
  Pop $1
  Sleep 300
  Delete "$INSTDIR\${EXENAME}"
  Delete "$INSTDIR\Licence.txt"
  Delete "$INSTDIR\THIRD_PARTY_LICENSES.txt"
  Delete "$INSTDIR\Desinstaller ${APPNAME}.exe"
  RMDir "$INSTDIR"
  SetShellVarContext all
  Delete "$SMPROGRAMS\${APPNAME}.lnk"
  Delete "$DESKTOP\${APPNAME}.lnk"
  DeleteRegKey HKLM "${UNINST_KEY}"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "${APPNAME}"
  SetShellVarContext current
  IfFileExists "$APPDATA\${APPNAME}\*.*" 0 done
    MessageBox MB_YESNO|MB_ICONQUESTION "Supprimer aussi tes réglages, tes voix et ta liste de sons ?" /SD IDNO IDNO done
    RMDir /r "$APPDATA\${APPNAME}"
  done:
  ; VB-Cable reste installé : d'autres logiciels peuvent s'en servir
SectionEnd
