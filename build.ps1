$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
New-Item -ItemType Directory -Path release -Force | Out-Null
$bin=(Get-ChildItem -Directory llvm-mingw* | Select-Object -First 1).FullName
if($bin){$env:Path="$bin\bin;$env:Path"}
i686-w64-mingw32-windres src/app.rc -o app.o
if($LASTEXITCODE){throw 'resource error'}
i686-w64-mingw32-clang++ src/main.cpp app.o -o release/定时关机.exe -std=c++17 -Os -Wall -static -fno-exceptions -fno-rtti -nostdlib++ -municode -mwindows -s "-Wl,--major-subsystem-version,6,--minor-subsystem-version,1" -lgdiplus -lgdi32 -lpowrprof -ladvapi32 -lshell32
if($LASTEXITCODE){throw 'compile error'}

