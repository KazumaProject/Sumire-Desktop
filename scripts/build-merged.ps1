param([string]$PlatformToolset = 'v143', [ValidateSet('0.0.8.1')][string]$Version = '0.0.8.1', [switch]$Cuda, [switch]$Vulkan, [switch]$SkipTests, [switch]$BundleJava, [switch]$NativeUtility, [switch]$Ninja, [string]$NinjaBuildDir)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$logDir = Join-Path $root 'build-logs'
New-Item -ItemType Directory -Path $logDir -Force | Out-Null
if (-not (Test-Path (Join-Path $root 'third_party/llama.cpp/llama.cpp'))) {
    throw 'Missing bundled legacy llama.cpp source.'
}
$build = Join-Path $root 'x64/Release'
$cmake = (Get-Command cmake -ErrorAction Stop).Source
if ($Ninja) {
    if (-not $NinjaBuildDir) { $NinjaBuildDir = Join-Path $root 'build-ninja' }
    $generator = @('-G','Ninja','-DCMAKE_BUILD_TYPE=Release','-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded','-DCMAKE_TRY_COMPILE_CONFIGURATION=Release')
    $win = Join-Path $NinjaBuildDir 'windows'
    & $cmake -S $root -B $win @generator
    if ($LASTEXITCODE -ne 0) { throw 'Desktop configure failed' }
    & $cmake --build $win --parallel 4
    if ($LASTEXITCODE -ne 0) { throw 'Desktop build failed' }
    New-Item -ItemType Directory -Path $build -Force | Out-Null
} else {
    $generator = @('-G','Visual Studio 17 2022','-A','x64','-T',$PlatformToolset)
    $msbuild = Get-Command msbuild -ErrorAction SilentlyContinue
    if (-not $msbuild) {
        $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
        if (-not (Test-Path $vswhere)) { throw 'Visual Studio with C++ build tools is required.' }
        $path = & $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
        if (-not $path) { throw 'MSBuild not found.' }
    } else { $path = $msbuild.Source }
    # Build the Windows projects directly; the modern Zenz executable is built by CMake below.
    # SolutionDir is needed by the original .vcxproj files when building them outside the solution.
    foreach ($project in @('Sumire.vcxproj','SumireSettings.vcxproj','SumireUninstaller.vcxproj','SumireInstaller.vcxproj')) {
        $targetName = if ($project -eq 'Sumire.vcxproj') {'Sumite-Desktop'} else {[IO.Path]::GetFileNameWithoutExtension($project)}
        $intermediate = Join-Path $root ('build-obj/' + $targetName)
        & $path (Join-Path $root $project) /m "/p:TargetName=$targetName" "/p:IntDir=$intermediate\" "/bl:$logDir\$targetName.binlog" /p:Configuration=Release /p:Platform=x64 "/p:PlatformToolset=$PlatformToolset" "/p:SolutionDir=$root\" "/p:OutDir=$root\x64\Release\"
        if ($LASTEXITCODE -ne 0) { throw "$project MSBuild failed: $LASTEXITCODE" }
    }
}
foreach ($name in @('Sumite-Desktop.dll','SumireSettings.exe','SumireUninstaller.exe','SumireInstaller.exe')) {
    if ($Ninja) { Copy-Item -LiteralPath (Join-Path $win $name) -Destination $build -Force }
    if (-not (Test-Path (Join-Path $build $name))) { throw "Missing build output: $name" }
}
# The two incompatible llama versions must never be linked into the same process.
$gpuArgs = @()
if ($Cuda) { $gpuArgs += '-DGGML_CUDA=ON' } else { $gpuArgs += '-DGGML_CUDA=OFF' }
if ($Vulkan) { $gpuArgs += '-DGGML_VULKAN=ON' } else { $gpuArgs += '-DGGML_VULKAN=OFF' }
foreach ($backend in @('desktop-zenz','desktop-ai')) {
    $src = Join-Path $root $backend
    $out = if ($Ninja) { Join-Path $NinjaBuildDir $backend } else { Join-Path $root ("build-" + $backend) }
    $argsList = @('-S',$src,'-B',$out) + $generator
    if ($backend -eq 'desktop-ai') { $argsList += $gpuArgs }
    & $cmake @argsList
    if ($LASTEXITCODE -ne 0) { throw "$backend configure failed" }
    $target = if ($backend -eq 'desktop-zenz') {'SumireZenzService'} else {'SumireDesktopAi'}
    & $cmake --build $out --config Release --target $target --parallel 4
    if ($LASTEXITCODE -ne 0) { throw "$backend build failed" }
    $binary = Get-ChildItem $out -Recurse -Filter "$target.exe" | Where-Object { $Ninja -or $_.FullName -match 'Release' } | Select-Object -First 1
    if (-not $binary) { throw "$target.exe not found" }
    Copy-Item $binary.FullName (Join-Path $build "$target.exe") -Force
}
if (-not $SkipTests) {
    $testBuild = if ($Ninja) { Join-Path $NinjaBuildDir 'tests' } else { Join-Path $root 'build-port-tests' }
    & $cmake -S (Join-Path $root 'tests') -B $testBuild @generator
    if ($LASTEXITCODE -ne 0) { throw 'Test configure failed' }
    & $cmake --build $testBuild --config Release --parallel 4
    if ($LASTEXITCODE -ne 0) { throw 'Test build failed' }
    & $cmake -E chdir $testBuild ctest -C Release --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw 'Port regression tests failed' }
}
$runtimeDir = ''
$utilityNativeDir = ''
if ($BundleJava -and $NativeUtility) { throw 'Choose either -BundleJava or -NativeUtility, not both.' }
if ($BundleJava) {
    if (-not $env:JAVA_HOME) { throw 'Set JAVA_HOME to an x64 OpenJDK 17+ JDK to bundle the utility runtime.' }
    $jlink = Join-Path $env:JAVA_HOME 'bin/jlink.exe'
    if (-not (Test-Path -LiteralPath $jlink)) { throw 'jlink.exe missing from JAVA_HOME.' }
    $runtimeDir = Join-Path $root 'build-utility-jre'
    if (Test-Path -LiteralPath $runtimeDir) { Remove-Item -LiteralPath $runtimeDir -Recurse -Force }
    & $jlink --add-modules java.base --strip-debug --no-header-files --no-man-pages --output $runtimeDir
    if ($LASTEXITCODE -ne 0) { throw 'Private utility Java runtime build failed.' }
    # Retain the JDK's legal notices and exercise the bundled runtime, not JAVA_HOME.
    $java = Join-Path $runtimeDir 'bin/java.exe'
    $jar = Join-Path $root 'dictionaries/android-runtime/utility/sumire-utility.jar'
    $probe = '0031002b0032003d' | & $java -cp $jar com.kazumaproject.markdownhelperkeyboard.converter.utility.UtilityStdin
    if ($LASTEXITCODE -ne 0 -or $probe -notcontains '0033') { throw 'Private utility Java runtime probe failed.' }
}
if ($NativeUtility) {
    if (-not $env:JAVA_HOME) { throw 'Set JAVA_HOME to a Windows x64 GraalVM JDK with Native Image.' }
    $ni = Join-Path $env:JAVA_HOME 'bin/native-image.cmd'
    if (-not (Test-Path -LiteralPath $ni)) { $ni = Join-Path $env:JAVA_HOME 'bin/native-image.exe' }
    if (-not (Test-Path -LiteralPath $ni)) { throw 'GraalVM native-image not found.' }
    $utilityNativeDir = Join-Path $root 'build-utility-native'
    New-Item -ItemType Directory -Path $utilityNativeDir -Force | Out-Null
    $jar = Join-Path $root 'dictionaries/android-runtime/utility/sumire-utility.jar'
    Push-Location $utilityNativeDir
    try {
        & $ni --no-fallback -cp $jar '-o' 'SumireUtility' 'com.kazumaproject.markdownhelperkeyboard.converter.utility.UtilityStdin'
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath './SumireUtility.exe')) { throw 'Native utility build failed.' }
        $probe = '0031002b0032003d' | & './SumireUtility.exe'
        if ($LASTEXITCODE -ne 0 -or $probe -notcontains '0033') { throw 'Native utility probe failed.' }
        $formulaProbe = '005c0066007200610063007b0061002b0062007d007b0063002b0064007d' | & './SumireUtility.exe'
        if ($LASTEXITCODE -ne 0 -or $formulaProbe -notcontains 'FORMULA') { throw 'Native utility formula probe failed.' }
        $legal = Join-Path $env:JAVA_HOME 'legal'
        if (-not (Test-Path -LiteralPath $legal)) { throw 'GraalVM legal notices missing.' }
        Copy-Item -LiteralPath $legal -Destination (Join-Path $utilityNativeDir 'legal') -Recurse -Force
    } finally { Pop-Location }
}
& (Join-Path $PSScriptRoot 'package-release.ps1') -Version $Version -Platform x64 -Configuration Release -UtilityRuntimeDir $runtimeDir -UtilityNativeDir $utilityNativeDir
