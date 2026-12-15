' LithoKraft launcher (Build L8, launch fix 2026-12-13): Vulkan (default). Starts the game with no visible window.
' Fix: the GUI exe crashed at start (CRT fail-fast, 0xC0000409) when launched with no stdout/stderr handles. This launcher hands it a log file
' for both (via a hidden cmd redirect), so output goes to logs\LithoKraft-console.log (previous run kept as .prev.log).
' Same flags as before: no V-sync, no FPS cap, AA off, pack_64. Saves, config and logs go to this folder's data\ (LL_DATA_ROOT).
Option Explicit
Dim fso, sh, dir, args, i, exe, logDir, log, prev
Set fso = CreateObject("Scripting.FileSystemObject")
Set sh = CreateObject("WScript.Shell")
dir = fso.GetParentFolderName(WScript.ScriptFullName)
sh.Environment("Process")("LL_DATA_ROOT") = dir & "\data"
sh.CurrentDirectory = dir
exe = dir & "\LithoKraft.exe"
logDir = dir & "\logs"
If Not fso.FolderExists(logDir) Then fso.CreateFolder(logDir)
log = logDir & "\LithoKraft-console.log"
prev = logDir & "\LithoKraft-console.prev.log"
On Error Resume Next
If fso.FileExists(log) Then fso.CopyFile log, prev, True
On Error GoTo 0
args = ""
For i = 0 To WScript.Arguments.Count - 1
  args = args & " """ & WScript.Arguments(i) & """"
Next
sh.Run "cmd.exe /d /c """"" & exe & """ --renderer vulkan --aa off --fps-cap off --no-vsync --pack pack_64" & args & " > """ & log & """ 2>&1""", 0, False
