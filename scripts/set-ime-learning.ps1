param([ValidateSet('off','low','medium','high')][string]$Strength='off',[switch]$Reset,[ValidateSet('legacy','strict','mixed')][string]$Eligibility)
$ErrorActionPreference='Stop'
$dir=Join-Path $env:LOCALAPPDATA 'SumireIME'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
$flag=Join-Path $dir 'learning.enabled'
$lockPath=Join-Path $dir 'learning-v2.lock'
$lock=$null
$until=[DateTime]::UtcNow.AddSeconds(3)
do {
    try { $lock=[IO.File]::Open($lockPath,[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None) }
    catch [IO.IOException] { Start-Sleep -Milliseconds 20 }
} while (-not $lock -and [DateTime]::UtcNow -lt $until)
if (-not $lock) { throw 'Learning database is busy; no changes were made.' }
try {
    if($Strength -eq 'off'){Remove-Item -LiteralPath $flag -ErrorAction SilentlyContinue}else{Set-Content -LiteralPath $flag -Value $Strength -Encoding ascii}
    if($PSBoundParameters.ContainsKey('Eligibility')){Set-Content -LiteralPath (Join-Path $dir 'learning.eligibility') -Value $Eligibility -Encoding ascii}
    if($Reset){foreach($file in @('learning-v2.tsv','learning-v2.tmp','learning-r9-backup.tsv','learning-r17-backup.tsv')){ $path=Join-Path $dir $file; if(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path -ErrorAction Stop}}}
} finally { $lock.Dispose() }
Write-Host "Learning: $Strength. Reset: $Reset"
