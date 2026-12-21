Unicode true
RequestExecutionLevel admin
ManifestDPIAware true
SetCompressor /SOLID lzma

!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"

!ifndef UNINSTALL_KEY
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\LumiMotion"
!endif
Name "LumiMotion ${APP_VERSION}"
OutFile "${SETUP_FILE}"
InstallDir "$LOCALAPPDATA\Programs\LumiMotion"
Icon "..\assets\branding\lumimotion-icon.ico"
UninstallIcon "..\assets\branding\lumimotion-icon.ico"

Var PreviousDir
Var PreviousVersion
Var WelcomeTitle
Var WelcomeText
Var StageDir
Var InstallProblem
Var RollbackFailed

!define MUI_FINISHPAGE_RUN "$INSTDIR\lumimotion.exe"
!define MUI_FINISHPAGE_RUN_NOTCHECKED

!define MUI_WELCOMEPAGE_TITLE "$WelcomeTitle"
!define MUI_WELCOMEPAGE_TEXT "$WelcomeText"
!insertmacro MUI_PAGE_WELCOME
!define MUI_PAGE_CUSTOMFUNCTION_PRE SkipUpgradeDirectory
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SimpChinese"

VIProductVersion "${APP_VERSION}.0"
VIAddVersionKey /LANG=${LANG_SIMPCHINESE} "ProductName" "LumiMotion"
VIAddVersionKey /LANG=${LANG_SIMPCHINESE} "ProductVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=${LANG_SIMPCHINESE} "FileDescription" "LumiMotion 安装程序"
VIAddVersionKey /LANG=${LANG_SIMPCHINESE} "FileVersion" "${APP_VERSION}"

Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_OK|MB_ICONSTOP "LumiMotion 需要 64 位 Windows。" /SD IDOK
        SetErrorLevel 1
        Abort
    ${EndIf}
    StrCpy $WelcomeTitle "安装 LumiMotion ${APP_VERSION}"
    StrCpy $WelcomeText "此向导将安装 LumiMotion ${APP_VERSION}。$\r$\n$\r$\n请选择下一步继续。"
    ReadRegStr $0 HKCU "${UNINSTALL_KEY}" "InstallLocation"
    ReadRegStr $1 HKCU "${UNINSTALL_KEY}" "DisplayName"
    ${If} $0 != ""
    ${AndIf} $1 == "LumiMotion"
        GetFullPathName $0 "$0"
        ${If} ${FileExists} "$0\lumimotion.exe"
        ${OrIf} ${FileExists} "$0\Uninstall.exe"
            StrCpy $PreviousDir $0
            StrCpy $INSTDIR $PreviousDir
            ReadRegStr $PreviousVersion HKCU "${UNINSTALL_KEY}" "DisplayVersion"
            ${If} $PreviousVersion == ""
                StrCpy $PreviousVersion "版本未知"
            ${EndIf}
            StrCpy $WelcomeTitle "替换已安装的 LumiMotion"
            StrCpy $WelcomeText "检测到 LumiMotion $PreviousVersion，安装目录为：$\r$\n$PreviousDir$\r$\n$\r$\n选择下一步，将程序替换为 ${APP_VERSION}。工程和个人设置将保留。"
        ${EndIf}
    ${EndIf}
FunctionEnd

Function SkipUpgradeDirectory
    ${If} $PreviousDir != ""
        Abort
    ${EndIf}
FunctionEnd

Function CheckAppClosed
    ${IfNot} ${FileExists} "$INSTDIR\lumimotion.exe"
        Return
    ${EndIf}
try_open:
    ClearErrors
    FileOpen $0 "$INSTDIR\lumimotion.exe" a
    IfErrors app_busy
    FileClose $0
    Return
app_busy:
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "无法写入旧版程序。请关闭 LumiMotion 后重试。" /SD IDCANCEL IDRETRY try_open
    SetErrorLevel 1
    Abort
FunctionEnd

; Check the installation tree before moving program files. A directory or junction
; at a managed file path is a conflict, never a file to replace.
Function CheckDirectory
    Pop $0
    System::Call 'kernel32::GetFileAttributesW(w "$INSTDIR$0") i.r1'
    ${If} $1 != -1
        IntOp $1 $1 & 0x410
        ${If} $1 != 16
            StrCpy $InstallProblem "$INSTDIR$0"
        ${EndIf}
    ${EndIf}
FunctionEnd

Function BackupFile
    ; Input: $0 contains a relative path to an installer-owned file.
    System::Call 'kernel32::GetFileAttributesW(w "$INSTDIR\$0") i.r1'
    ${If} $1 == -1
        Return
    ${EndIf}
    IntOp $1 $1 & 0x410
    ${If} $1 != 0
        StrCpy $InstallProblem "$INSTDIR\$0"
        Return
    ${EndIf}
    ${GetParent} "$StageDir\backup\$0" $1
    ClearErrors
    CreateDirectory "$1"
    IfErrors backup_failed
    Rename "$INSTDIR\$0" "$StageDir\backup\$0"
    IfErrors backup_failed
    Return
backup_failed:
    StrCpy $InstallProblem "$INSTDIR\$0"
FunctionEnd

Function PromoteFile
    Pop $0
    Call BackupFile
    ${If} $InstallProblem != ""
        Return
    ${EndIf}
    ${GetParent} "$INSTDIR\$0" $1
    ClearErrors
    CreateDirectory "$1"
    IfErrors promote_failed
    Rename "$StageDir\incoming\$0" "$INSTDIR\$0"
    IfErrors promote_failed
    Return
promote_failed:
    StrCpy $InstallProblem "$INSTDIR\$0"
FunctionEnd

Function RestoreFile
    Pop $0
    ; A staged file that no longer exists was successfully moved into place.
    ${IfNot} ${FileExists} "$StageDir\incoming\$0"
        Delete "$INSTDIR\$0"
        ${If} ${FileExists} "$INSTDIR\$0"
            StrCpy $RollbackFailed 1
        ${EndIf}
    ${EndIf}
    ${If} ${FileExists} "$StageDir\backup\$0"
        ClearErrors
        Rename "$StageDir\backup\$0" "$INSTDIR\$0"
        IfErrors 0 +2
        StrCpy $RollbackFailed 1
    ${EndIf}
FunctionEnd

!macro CheckPayloadDir Path
    ${If} $InstallProblem == ""
        Push "\${Path}"
        Call CheckDirectory
    ${EndIf}
!macroend
!macro PromotePayloadFile Path
    ${If} $InstallProblem == ""
        Push "${Path}"
        Call PromoteFile
    ${EndIf}
!macroend
!macro RestorePayloadFile Path
    Push "${Path}"
    Call RestoreFile
!macroend

!include "${PAYLOAD_PLAN}"

Function CleanStage
    ${If} $StageDir != ""
    ${AndIf} $RollbackFailed != 1
        SetOutPath "$INSTDIR"
        RMDir /r "$StageDir"
        StrCpy $StageDir ""
    ${EndIf}
FunctionEnd

Function .onGUIEnd
    Call CleanStage
FunctionEnd

Section "LumiMotion"
    SetShellVarContext current
    Call CheckAppClosed
    StrCpy $InstallProblem ""
    StrCpy $RollbackFailed 0
    Push ""
    Call CheckDirectory
    !insertmacro VisitPayloadDirs CheckPayloadDir
    ${If} $InstallProblem != ""
        MessageBox MB_OK|MB_ICONSTOP "安装目录中存在冲突：$\r$\n$InstallProblem" /SD IDOK
        SetErrorLevel 1
        Abort
    ${EndIf}

    ; Unpack next to the installed files so promotion and backup use same-volume moves.
    ClearErrors
    CreateDirectory "$INSTDIR"
    IfErrors stage_failed
    GetTempFileName $StageDir "$INSTDIR"
    IfErrors stage_failed
    Delete "$StageDir"
    SetOutPath "$StageDir\incoming"
    IfErrors stage_failed
    File /r "${PAYLOAD_DIR}\*"
    IfErrors stage_failed
    WriteUninstaller "$StageDir\incoming\Uninstall.exe"
    IfErrors stage_failed

    !insertmacro VisitPayloadFiles PromotePayloadFile
    !insertmacro PromotePayloadFile "Uninstall.exe"
    ${If} $InstallProblem != ""
        !insertmacro VisitPayloadFiles RestorePayloadFile
        !insertmacro RestorePayloadFile "Uninstall.exe"
        ${If} $RollbackFailed == 1
            MessageBox MB_OK|MB_ICONSTOP "替换失败，部分旧文件仍保存在：$\r$\n$StageDir\backup" /SD IDOK
        ${Else}
            MessageBox MB_OK|MB_ICONSTOP "无法替换程序文件：$\r$\n$InstallProblem$\r$\n安装变更已撤回。" /SD IDOK
        ${EndIf}
        Call CleanStage
        SetErrorLevel 1
        Abort
    ${EndIf}
    Call CleanStage

    CreateDirectory "$SMPROGRAMS\LumiMotion"
    CreateShortCut "$SMPROGRAMS\LumiMotion\LumiMotion.lnk" "$INSTDIR\lumimotion.exe"

    ClearErrors
    ${If} $DESKTOP != ""
        CreateShortCut "$DESKTOP\LumiMotion.lnk" "$INSTDIR\lumimotion.exe" "" "$INSTDIR\lumimotion.exe" 0
    ${Else}
        SetErrors
    ${EndIf}
    ${If} ${Errors}
        MessageBox MB_OK|MB_ICONEXCLAMATION "LumiMotion 已安装，但无法创建桌面快捷方式。可以从开始菜单打开 LumiMotion。" /SD IDOK
        ClearErrors
    ${EndIf}

    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "LumiMotion"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${APP_VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\lumimotion.exe,0"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '$\"$INSTDIR\Uninstall.exe$\"'
    WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '$\"$INSTDIR\Uninstall.exe$\" /S'
    WriteRegStr HKCU "${UNINSTALL_KEY}" "URLInfoAbout" "https://github.com/CMLimit/Lumimotion"
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
    Goto install_done
stage_failed:
    Call CleanStage
    MessageBox MB_OK|MB_ICONSTOP "无法准备安装文件。请检查目录权限和磁盘空间。" /SD IDOK
    SetErrorLevel 1
    Abort
install_done:
SectionEnd

Section "Uninstall"
    SetShellVarContext current

    Delete "$INSTDIR\lumimotion.exe"
    ${If} ${FileExists} "$INSTDIR\lumimotion.exe"
        MessageBox MB_OK|MB_ICONSTOP "请关闭 LumiMotion 后再卸载。" /SD IDOK
        SetErrorLevel 1
        Abort
    ${EndIf}

    ; Remove only the files installed by this package.
    !include "${UNINSTALL_MANIFEST}"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
    ${If} $DESKTOP != ""
        Delete "$DESKTOP\LumiMotion.lnk"
    ${EndIf}
    Delete "$SMPROGRAMS\LumiMotion\LumiMotion.lnk"
    RMDir "$SMPROGRAMS\LumiMotion"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
SectionEnd
