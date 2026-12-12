' LithoKraft launcher (Build L6, 2026-12-12): Vulkan (default). Starts the game with no console window.
' Same flags as Play-L5: no V-sync, no FPS cap, AA off, pack_64. Saves, config and logs go to this folder's data\
' (LL_DATA_ROOT). Console output from the exe goes to logs\LithoKraft-console.log next to the exe.
Option Explicit
Dim fso, sh, dir, args, i
Set fso = CreateObject("Scripting.FileSystemObject")
Set sh = CreateObject("WScript.Shell")
dir = fso.GetParentFolderName(WScript.ScriptFullName)
sh.Environment("Process")("LL_DATA_ROOT") = dir & "\data"
sh.CurrentDirectory = dir
args = ""
For i = 0 To WScript.Arguments.Count - 1
  args = args & " """ & WScript.Arguments(i) & """"
Next
sh.Run """" & dir & "\LithoKraft.exe"" --renderer vulkan --aa off --fps-cap off --no-vsync --pack pack_64" & args, 1, False
