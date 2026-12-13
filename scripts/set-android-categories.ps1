param([string[]]$Category = @(), [switch]$List)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$allowed = @(Get-Content -LiteralPath (Join-Path $root 'dictionaries/android-category-ids.txt'))
if ($List) { $allowed; return }
foreach ($id in $Category) {
    if ($id -cnotin $allowed) { throw "Unknown dictionary category: $id" }
}
$dir = Join-Path $env:LOCALAPPDATA 'SumireIME'
New-Item -Path $dir -ItemType Directory -Force | Out-Null
$file = Join-Path $dir 'enabled-categories.txt'
[IO.File]::WriteAllLines($file, [string[]]@($Category | Sort-Object -Unique), [Text.UTF8Encoding]::new($false))
Write-Host "Saved: $file. Restart applications using the IME (or sign out and back in)."
