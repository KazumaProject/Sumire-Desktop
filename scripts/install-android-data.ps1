param([Parameter(Mandatory=$true)][string]$ImportDirectory,[switch]$Replace)
$ErrorActionPreference='Stop'
$src=(Resolve-Path -LiteralPath $ImportDirectory).Path
$dest=Join-Path $env:LOCALAPPDATA 'SumireIME'
if (!(Test-Path -LiteralPath (Join-Path $src 'import-report.json') -PathType Leaf)) {throw 'Not a Sumire Android import directory.'}
$names=@('android-symbols.json','android-clipboard.json','android-prompts.json','android-templates.json','android-user-dictionary.tsv','android-system-user-dictionary.tsv','android-romaji.tsv','tail-prediction.mode','learning-v2.tsv','ng-words.tsv','candidate-order.tsv','android-migration-source.json','android-ngram-rules.tsv','android-original-system.zip') | Where-Object {Test-Path -LiteralPath (Join-Path $src $_) -PathType Leaf}
if (!$names) {throw 'No supported runtime files in this import.'}
New-Item -ItemType Directory -Force -Path $dest | Out-Null
$lock=[IO.File]::Open((Join-Path $dest 'learning-v2.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
$backup=Join-Path $dest ('android-import-backup-'+[Guid]::NewGuid().ToString('N'))
$staged=@();$applied=@();$saved=@()
try {
    foreach ($name in $names) {if ((Test-Path -LiteralPath (Join-Path $dest $name)) -and !$Replace) {throw ('Existing data: '+$name+'. Use -Replace only after reviewing the import.')}}
    New-Item -ItemType Directory -Path $backup | Out-Null
    foreach ($name in $names) {
        $target=Join-Path $dest $name
        if (Test-Path -LiteralPath $target) {Copy-Item -LiteralPath $target -Destination (Join-Path $backup $name);$saved+= $name}
        $tmp=Join-Path $dest ($name+'.import-'+[Guid]::NewGuid().ToString('N'))
        Copy-Item -LiteralPath (Join-Path $src $name) -Destination $tmp
        $staged+= [pscustomobject]@{Name=$name;Path=$tmp}
    }
    foreach ($item in $staged) {
        $target=Join-Path $dest $item.Name
        if (Test-Path -LiteralPath $target) {[IO.File]::Replace($item.Path,$target,[NullString]::Value)} else {[IO.File]::Move($item.Path,$target)}
        $applied+= $item.Name
    }
    Write-Host "Installed: $($names -join ', '). Backup: $backup"
    Write-Host 'Restart apps using Sumire. Learning is not automatically enabled.'
} catch {
    foreach ($name in $applied) {
        $target=Join-Path $dest $name
        if ($saved -contains $name) {Copy-Item -LiteralPath (Join-Path $backup $name) -Destination $target -Force} else {Remove-Item -LiteralPath $target -ErrorAction SilentlyContinue}
    }
    throw
} finally {
    foreach ($item in $staged) {if (Test-Path -LiteralPath $item.Path) {Remove-Item -LiteralPath $item.Path -ErrorAction SilentlyContinue}}
    $lock.Dispose()
}
