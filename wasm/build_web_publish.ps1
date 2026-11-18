# Path-clean -O3 web build for publishing (no NDEBUG: the Release/NDEBUG build needs the shipping key).
# Same flags as the r6 web build, plus:
#   - the tree is built through a subst drive (L:) so baked -D paths read L:/... instead of a private path
#   - -ffile-prefix-map turns __FILE__ (asserts, logs) into lithokraft/... and angelscript/...
# Outputs land in build\wasm-publish\out (raw, stripped, lkp2). Sim code and flags are otherwise unchanged.
param([string]$Tree = 'D:\scratch\lithokraft-2026-11-17', [string]$Drive = 'L:',
      [string]$Angel = 'D:\scratch\_retired\wk-2026-11-09\recorder-build\_deps\angelscript-src',
      [string]$Llvm = 'D:\scratch\toolchain-llvm-20.1.8\clang+llvm-20.1.8-x86_64-pc-windows-msvc',
      [string]$Log = "$env:TEMP\lk-wasm-publish.log")
$ErrorActionPreference = 'Continue'
try { $me = Get-Process -Id $PID; $me.PriorityClass = 'BelowNormal'; $me.ProcessorAffinity = [IntPtr]15 } catch {}
$cmake = 'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ninja = 'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
$env:PATH = (Split-Path $ninja) + ';' + $env:PATH
function L($m) { Add-Content $Log ("{0} {1}" -f (Get-Date -Format 'HH:mm:ss'), $m) }
Set-Content $Log "==== wasm publish build start $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') ===="
$made = $false
if (-not (Test-Path "$Drive\")) { subst $Drive $Tree; $made = $true; L "subst $Drive -> $Tree" }
$angelFwd = $Angel.Replace('\','/')
$pm = "-ffile-prefix-map=$Drive/=lithokraft/ -ffile-prefix-map=$Drive\=lithokraft/ -ffile-prefix-map=$angelFwd=angelscript -ffile-prefix-map=$Angel=angelscript"
$build = "$Drive\build\wasm-publish"
$cfg = @('-S', "$Drive\engine", '-B', $build, '-G', 'Ninja',
  "-DCMAKE_TOOLCHAIN_FILE=$Drive\cmake\lk-wasm32-toolchain.cmake",
  '-DCMAKE_BUILD_TYPE=Release', "-DCMAKE_CXX_FLAGS_RELEASE=-O3 $pm", "-DCMAKE_C_FLAGS_RELEASE=-O3 $pm",
  "-DLK_LLVM_HOME=$Llvm", '-DFETCHCONTENT_FULLY_DISCONNECTED=ON', "-DFETCHCONTENT_SOURCE_DIR_ANGELSCRIPT=$Angel",
  '-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=OFF', "-DCMAKE_MAKE_PROGRAM=$ninja")
L ("configure: " + ($cfg -join ' '))
& $cmake @cfg *>> $Log; $rc = $LASTEXITCODE; L "configure exit=$rc"
if ($rc -eq 0) { & $ninja -C $build -j4 lithokraft lithokraft_single *>> $Log; $rc = $LASTEXITCODE; L "ninja exit=$rc" }
if ($rc -eq 0) { & 'C:\Python314\python.exe' "$Drive\wasm\publish_pack.py" $Drive\ $build *>> $Log; $rc = $LASTEXITCODE; L "pack exit=$rc" }
if ($made) { subst $Drive /d; L "subst $Drive removed" }
L "DONE rc=$rc"
exit $rc
