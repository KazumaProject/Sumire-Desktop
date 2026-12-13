$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$files=Get-ChildItem (Join-Path $root 'android-utility') -Filter '*.kt' | ForEach-Object FullName
$out=Join-Path $root 'dictionaries/android-runtime/utility/sumire-utility.jar'
& kotlinc @files -include-runtime -jvm-target 17 -d $out
if($LASTEXITCODE -ne 0){throw 'Kotlin utility compilation failed'}

$bridge = Join-Path ([System.IO.Path]::GetTempPath()) ('sumire-utility-' + [guid]::NewGuid())
New-Item -ItemType Directory -Path $bridge | Out-Null
try {
    & javac -encoding UTF-8 --release 17 -cp $out -d $bridge (Join-Path $root 'android-utility/UtilityStdin.java')
    if($LASTEXITCODE -ne 0){throw 'Stdin bridge compilation failed'}
    & jar uf $out -C $bridge com
    if($LASTEXITCODE -ne 0){throw 'Stdin bridge packaging failed'}
} finally { Remove-Item -LiteralPath $bridge -Recurse -Force }
