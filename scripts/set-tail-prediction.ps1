param([ValidateSet('conservative','standard','aggressive')][string]$Mode='conservative')
$ErrorActionPreference='Stop'
$dir=Join-Path $env:LOCALAPPDATA 'SumireIME'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
Set-Content -LiteralPath (Join-Path $dir 'tail-prediction.mode') -Value $Mode -Encoding ascii
Write-Host "Tail prediction mode: $Mode"
