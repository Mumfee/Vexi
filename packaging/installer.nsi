!include "MUI2.nsh"
!include "FileFunc.nsh"

; General Configuration
Name "Vexi"
OutFile "/workspace/releases/Windows/Installer/Vexi-Installer.exe"
InstallDir "$LOCALAPPDATA\Programs\Vexi"
InstallDirRegKey HKCU "Software\Vexi" "InstallDir"
RequestExecutionLevel user

; Modern UI Configuration
!define MUI_ICON "/workspace/data/app.ico"
!define MUI_UNICON "/workspace/data/app.ico"
!define MUI_ABORTWARNING

; Pages
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\vexi.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Launch Vexi now"
!insertmacro MUI_PAGE_FINISH

; Uninstaller Pages
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

; Languages
!insertmacro MUI_LANGUAGE "English"

Section "Vexi Core" SecCore
    SetOutPath "$INSTDIR"

    ; Copy all application files (excluding .portable so installed edition uses user AppData)
    File /r /x .portable /x *.zip /workspace/releases/Windows/staging/*

    ; Store installation folder
    WriteRegStr HKCU "Software\Vexi" "InstallDir" "$INSTDIR"

    ; Create uninstaller
    WriteUninstaller "$INSTDIR\uninstall.exe"

    ; Windows Add/Remove Programs integration
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Vexi" "DisplayName" "Vexi"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Vexi" "DisplayIcon" "$INSTDIR\vexi.exe,0"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Vexi" "DisplayVersion" "1.2.0"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Vexi" "Publisher" "Mumfee"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Vexi" "UninstallString" '"$INSTDIR\uninstall.exe"'
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Vexi" "NoModify" 1
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Vexi" "NoRepair" 1

    ; Register .flag file association
    WriteRegStr HKCU "Software\Classes\.flag" "" "Vexi.Project"
    WriteRegStr HKCU "Software\Classes\Vexi.Project" "" "Vexi Flag Project"
    WriteRegStr HKCU "Software\Classes\Vexi.Project\DefaultIcon" "" "$INSTDIR\vexi.exe,0"
    WriteRegStr HKCU "Software\Classes\Vexi.Project\shell\open\command" "" '"$INSTDIR\vexi.exe" "%1"'

    ; Shortcuts
    CreateDirectory "$SMPROGRAMS\Vexi"
    CreateShortcut "$SMPROGRAMS\Vexi\Vexi.lnk" "$INSTDIR\vexi.exe" "" "$INSTDIR\vexi.exe" 0
    CreateShortcut "$SMPROGRAMS\Vexi\Uninstall.lnk" "$INSTDIR\uninstall.exe" "" "$INSTDIR\uninstall.exe" 0
    CreateShortcut "$DESKTOP\Vexi.lnk" "$INSTDIR\vexi.exe" "" "$INSTDIR\vexi.exe" 0
SectionEnd

Section "Uninstall"
    ; Remove Start Menu shortcuts
    Delete "$SMPROGRAMS\Vexi\Vexi.lnk"
    Delete "$SMPROGRAMS\Vexi\Uninstall.lnk"
    RMDir "$SMPROGRAMS\Vexi"

    ; Remove Desktop shortcut
    Delete "$DESKTOP\Vexi.lnk"

    ; Remove Registry keys
    DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\Vexi"
    DeleteRegKey HKCU "Software\Classes\Vexi.Project"
    DeleteRegKey HKCU "Software\Classes\.flag"
    DeleteRegKey HKCU "Software\Vexi"

    ; Remove installed files
    RMDir /r "$INSTDIR"
SectionEnd
