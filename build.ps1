param(
    [string]$Provider = "$PSScriptRoot/../BhashOpenSSL",
    [string]$Compiler = $env:BHASH_COMPILER_JAR,
    [string]$Llvm = "$env:ProgramFiles/LLVM/bin",
    [switch]$ReuseProvider,
    [switch]$Test,
    [switch]$ReuseSession
)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$Provider = (Resolve-Path $Provider).Path
if (!$Compiler) { $Compiler = "$Provider/devtools-work/compiler.jar" }
$Compiler = (Resolve-Path $Compiler).Path
if ((Get-FileHash $Compiler -Algorithm SHA256).Hash -ne '8f8ac2799220962dd55eabb91758217dbcefbf3777faa687d13be6e53190799b') {
    throw 'Expected the Bhash 0.34.0 compiler JAR.'
}
$clang = "$Llvm/clang.exe"
$out = (New-Item -ItemType Directory -Path build -Force).FullName
function Run([string]$program, [string[]]$arguments) {
    & $program @arguments
    if ($LASTEXITCODE) { throw "$program failed with exit code $LASTEXITCODE" }
}
$vs = & "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Install Visual Studio C++ build tools and the Windows SDK.' }
$vc = Get-ChildItem "$vs/VC/Tools/MSVC" -Directory | Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
$kit = "${env:ProgramFiles(x86)}/Windows Kits/10"
$sdk = Get-ChildItem "$kit/Lib" -Directory | Where-Object { Test-Path "$($_.FullName)/um/x64/kernel32.lib" } | Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
$inc = "$kit/Include/$($sdk.Name)"
$env:INCLUDE = "$($vc.FullName)/include;$inc/ucrt;$inc/shared;$inc/um"
$env:LIB = "$($vc.FullName)/lib/x64;$($sdk.FullName)/ucrt/x64;$($sdk.FullName)/um/x64"
$flags = @('-std=c17','-O2',"-I$Provider/compat/include","-I$Provider/include","-I$Provider/compat")
$objects = @("$out/library.obj")
if (!$ReuseProvider) {
    Push-Location $Provider
    try {
        $sources = @(Get-Content src/library_sources.txt) + 'src/windows_platform.bhash','src/windows_socket.bhash','src/windows_file.bhash'
        Run java @('-Dfile.encoding=UTF-8','--class-path',$Compiler,'tools/EmitStatic.java',($sources -join ','),'src/exports.txt',"$out/library.ll",'windows')
    } finally { Pop-Location }
    Run $clang @('-O2','-ffunction-sections','-mllvm','-disable-loop-idiom-all','-c',"$out/library.ll",'-o',"$out/library.obj")
}
foreach ($file in Get-ChildItem "$Provider/compat/*.c") {
    $object = "$out/$($file.BaseName).obj"
    if (!$ReuseProvider) { Run $clang ($flags + @('-c',$file.FullName,'-o',$object)) }
    $objects += $object
}
# Reuse the provider's scalar emitter for the application's native ABI.
# The local bindings are linked into the executable, rather than imported from DLLs.
if (!$ReuseSession) {
$emitter = (Get-Content "$Provider/tools/EmitStatic.java" -Raw).Replace('tools/winapi.txt','bindings.txt').Replace('declare dllimport ', 'declare ')
$emitter = $emitter.Replace('int adapter = functionId(names, "विंडोजप्रणालीकॉल");','if (names.containsValue("विंडोजप्रणालीकॉल")) { int adapter = functionId(names, "विंडोजप्रणालीकॉल");')
$emitter = $emitter.Replace('Integer.toString(adapter)));','Integer.toString(adapter))); }')
Set-Content "$out/EmitStatic.java" $emitter -Encoding utf8
Run java @('-Dfile.encoding=UTF-8','--class-path',$Compiler,"$out/EmitStatic.java",'session.bhash','session.exports',"$out/session.ll",'windows')
Run $clang @('-O2','-c',"$out/session.ll",'-o',"$out/session.obj")
}
$name = 'remote'
if ($Test) {
    $flags += '-DDESKTOP_PORT=43390','-DHOME_PORT=43589','-DVIEWER_PORT=43590'
    $name = 'remote-test'
}
Run $clang ($flags + @('-Wall','-Wextra','-Werror','-fuse-ld=lld','platform.c',"$out/session.obj") + $objects + @('-lkernel32','-lbcrypt','-lws2_32','-ladvapi32','-lcrypt32','-lshell32','-o',"$out/$name.exe"))
