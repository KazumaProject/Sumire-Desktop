param([string]$GgufModel='', [string]$RerankModel='', [string]$TranslationLanguage='', [string]$TranslationLanguageName='', [switch]$Grammar, [switch]$Gpu, [switch]$Disable, [ValidateSet('standard','formal','kana','none')][string]$Style='standard')
$ErrorActionPreference='Stop'
if (-not $Disable) { foreach($p in @($GgufModel,$RerankModel)) { if($p -and -not (Test-Path -LiteralPath $p -PathType Leaf)){throw "Model not found: $p"} } }
if($GgufModel -and -not $Disable){$GgufModel=(Resolve-Path -LiteralPath $GgufModel).Path}
if($RerankModel -and -not $Disable){$RerankModel=(Resolve-Path -LiteralPath $RerankModel).Path}
$values=@{SUMIRE_RERANK_STYLE=$Style;SUMIRE_AI_MODEL=$GgufModel;SUMIRE_RERANK_MODEL=$RerankModel;SUMIRE_AI_TRANSLATE_LANGUAGE=$TranslationLanguage;SUMIRE_AI_TRANSLATE_LANGUAGE_NAME=$TranslationLanguageName;SUMIRE_AI_GRAMMAR=$(if($Grammar){'1'}else{'0'});SUMIRE_AI_GPU=$(if($Gpu){'1'}else{'0'})}
foreach($key in $values.Keys){$v=if($Disable){''}else{$values[$key]};[Environment]::SetEnvironmentVariable($key,$v,'User')}
Write-Host 'Restart applications / sign out and back in to apply the settings.'
