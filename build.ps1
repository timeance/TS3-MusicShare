param([switch]$Test)
$ErrorActionPreference = 'Stop'
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') { throw 'Run from an x64 Visual Studio developer shell.' }
if (!$env:TS3_SDK) { throw 'Set TS3_SDK to the TeamSpeak 3 plugin SDK root.' }
if (!$env:QT_INCLUDE_DIR) { $env:QT_INCLUDE_DIR = Join-Path $env:QT_ROOT 'include' }
if (!$env:QT_LIB_DIR) { $env:QT_LIB_DIR = Join-Path $env:QT_ROOT 'lib' }
if ($Test -and !$env:QT_BIN_DIR) { $env:QT_BIN_DIR = Join-Path $env:QT_ROOT 'bin' }

function Run([string]$tool, [string[]]$arguments) {
    & $tool @arguments
    if ($LASTEXITCODE -ne 0) { throw "$tool exited with $LASTEXITCODE" }
}

$version = (Select-String -Path "$PSScriptRoot/package.ini" -Pattern '^Version = ([\d.]+)$').Matches[0].Groups[1].Value
$work = New-Item -ItemType Directory -Path "$PSScriptRoot/.build/$([guid]::NewGuid())"
$stage = New-Item -ItemType Directory -Path "$work/package/plugins/audio_share"
$qt = $env:QT_INCLUDE_DIR
$flags = @('/nologo','/std:c++17','/MD','/O2','/EHsc','/utf-8','/DWIN32','/DUNICODE','/D_UNICODE',
           '/DQT_NO_DEBUG',"/I$PSScriptRoot/src","/I$env:TS3_SDK/include","/I$qt","/I$qt/QtCore","/I$qt/QtGui","/I$qt/QtWidgets")
$libs = @("/LIBPATH:$env:QT_LIB_DIR",'Qt5Core.lib')
$audio = @('Mmdevapi.lib','ole32.lib','user32.lib')
$oldPath = $env:Path
Push-Location $work
try {
    Copy-Item "$PSScriptRoot/package.ini" package
    Run cl ($flags + @('/LD',"$PSScriptRoot/src/plugin.cpp","$PSScriptRoot/src/song.cpp",'/link',
        '/OUT:package/plugins/audio_share_win64.dll','/IMPLIB:audio_share.lib','Qt5Gui.lib','Qt5Widgets.lib','windowsapp.lib') + $libs + $audio)
    Run dotnet @('publish',"$PSScriptRoot/Bot/Musie.csproj",'-c','Release','-o','publish')
    Copy-Item publish/*.dll,publish/*.json $stage
    if ($Test) {
        $env:Path = "$env:QT_BIN_DIR;$oldPath"
        Run cl ($flags + @("$PSScriptRoot/tests/flowtest.cpp",'/link') + $libs)
        Run .\flowtest.exe @()
        Run cl ($flags + @("$PSScriptRoot/tests/test.cpp",'/link','winmm.lib') + $audio)
        Set-Location package
        Run ..\test.exe @()
        Run dotnet @('plugins/audio_share/Musie.dll','--test')
        Set-Location $work
    }
    Copy-Item "$PSScriptRoot/docs/THIRD_PARTY.md","$PSScriptRoot/LICENSE" $stage
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $package = "$work/TS3-Audio-Share-$version-win64.ts3_plugin"
    $root = (Get-Item package).FullName
    $zip = [IO.Compression.ZipFile]::Open($package, 'Create')
    try {
        foreach ($file in Get-ChildItem $root -File -Recurse) {
            $entry = $file.FullName.Substring($root.Length + 1).Replace('\','/')
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $file.FullName, $entry)
        }
    } finally { $zip.Dispose() }
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $hash = $sha.ComputeHash([IO.File]::ReadAllBytes($package))
        Write-Output "$([BitConverter]::ToString($hash).Replace('-', ''))  $package"
    } finally { $sha.Dispose() }
} finally {
    $env:Path = $oldPath
    Pop-Location
}
