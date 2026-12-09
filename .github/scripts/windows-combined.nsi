!include "x64.nsh"
Name "The Secret Chronicles of Dr. M. ${TSC_VERSION}"
OutFile "..\dist\TSC-${TSC_VERSION}-windows.exe"
RequestExecutionLevel admin
SilentInstall normal
Page instfiles
Section
  ClearErrors
  InitPluginsDir
  SetOutPath "$PLUGINSDIR"
  ${If} ${RunningX64}
    File /oname=tsc-child.exe "tsc-win64.exe"
  ${Else}
    File /oname=tsc-child.exe "tsc-win32.exe"
  ${EndIf}
  ${If} ${Errors}
    SetErrorLevel 1
    Abort "Could not extract the TSC installer."
  ${EndIf}

  ExecWait '"$PLUGINSDIR\tsc-child.exe" /S' $0
  ${If} ${Errors}
    SetErrorLevel 1
    Abort "Could not start the TSC installer."
  ${EndIf}
  ${If} $0 != 0
    SetErrorLevel $0
    Abort "The TSC installer exited with code $0."
  ${EndIf}
SectionEnd
