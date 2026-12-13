' Console-free launcher (double-click this file).
' Batch files always flash a console window; this one starts javaw hidden.

Dim fso, sh, dir, jar
Set fso = CreateObject("Scripting.FileSystemObject")
Set sh  = CreateObject("WScript.Shell")

dir = fso.GetParentFolderName(WScript.ScriptFullName)
jar = dir & "\build\ctrl_software.jar"

If Not fso.FileExists(jar) Then
    sh.Run "cmd /c " & Chr(34) & dir & "\build.bat" & Chr(34), 1, True
End If

If fso.FileExists(jar) Then
    sh.Run "javaw -jar " & Chr(34) & jar & Chr(34), 0, False
Else
    MsgBox "Build failed. Run build.bat to see details.", vbExclamation, "Pico Pointer"
End If
