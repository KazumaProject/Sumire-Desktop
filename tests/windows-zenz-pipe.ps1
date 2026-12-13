# Run only on a clean Windows test runner without an installed/running Sumire service.
param([Parameter(Mandatory=$true)][string]$ServiceExe)
$ErrorActionPreference = 'Stop'
$sid = [System.Security.Principal.WindowsIdentity]::GetCurrent().User.Value
$session = (Get-Process -Id $PID).SessionId
$pipeName = "SumireZenzService-R9-$sid-$session"
if (Get-Process -Name SumireZenzService -ErrorAction SilentlyContinue) { throw 'Use a clean test environment; an existing service is running.' }
$exe = (Resolve-Path -LiteralPath $ServiceExe).Path
$service = Start-Process -FilePath $exe -WindowStyle Hidden -PassThru
function Connect-TestPipe {
    $p = [System.IO.Pipes.NamedPipeClientStream]::new('.', $pipeName, [System.IO.Pipes.PipeDirection]::InOut, [System.IO.Pipes.PipeOptions]::Asynchronous)
    try { $p.Connect(5000); return $p } catch { $p.Dispose(); throw }
}
function Read-Bounded([System.IO.Pipes.NamedPipeClientStream]$Pipe, [byte[]]$Buffer, [int]$Offset, [int]$Count) {
    $cts = [System.Threading.CancellationTokenSource]::new(6000)
    try { return $Pipe.ReadAsync($Buffer, $Offset, $Count, $cts.Token).GetAwaiter().GetResult() } finally { $cts.Dispose() }
}
try {
    $p = Connect-TestPipe
    try {
        # Truncated request: server must not block a worker indefinitely.
        $p.WriteByte(4)
        $watch = [System.Diagnostics.Stopwatch]::StartNew()
        $closed = $false
        try { $one = [byte[]]::new(1); $closed = (Read-Bounded $p $one 0 1) -eq 0 }
        catch [System.IO.IOException] { $closed = $true }
        if (-not $closed -or $watch.ElapsedMilliseconds -gt 5500) { throw 'Incomplete request did not close within the expected time.' }
        Write-Host ('Partial-header connection closed after {0} ms' -f $watch.ElapsedMilliseconds)
    } finally { $p.Dispose() }
    $p = Connect-TestPipe
    try {
        # Generate request with an isolated UTF-16 high surrogate: reject before model loading.
        $header = [byte[]]::new(32)
        [BitConverter]::GetBytes([uint32]4).CopyTo($header,0)
        [BitConverter]::GetBytes([uint32]1).CopyTo($header,4)
        [BitConverter]::GetBytes([uint32]1).CopyTo($header,8)
        [BitConverter]::GetBytes([uint32]1000).CopyTo($header,28)
        $p.Write($header,0,$header.Length)
        $bad = [byte[]](0,216); $p.Write($bad,0,2)
        $one = [byte[]]::new(1); $closed = $false
        try { $closed = (Read-Bounded $p $one 0 1) -eq 0 } catch [System.IO.IOException] { $closed = $true }
        if (-not $closed) { throw 'Invalid UTF-16 was not rejected.' }
    } finally { $p.Dispose() }
    $p = Connect-TestPipe
    try {
        # WarmUp, empty model path: deterministic error, no real model necessary.
        $header = [byte[]]::new(32); [BitConverter]::GetBytes([uint32]4).CopyTo($header,0); [BitConverter]::GetBytes([uint32]2).CopyTo($header,4)
        $p.Write($header,0,$header.Length)
        $response = [byte[]]::new(12); $offset = 0
        while ($offset -lt $response.Length) { $n = Read-Bounded $p $response $offset ($response.Length - $offset); if ($n -le 0) { throw 'Truncated response' }; $offset += $n }
        if ([BitConverter]::ToUInt32($response,0) -ne 4 -or [BitConverter]::ToUInt32($response,4) -ne 2 -or [BitConverter]::ToUInt32($response,8) -ne 0) { throw 'Unexpected response for missing model.' }
        Write-Host 'Follow-up request returned the expected model error.'
    } finally { $p.Dispose() }
} finally {
    if (-not $service.HasExited) { Stop-Process -Id $service.Id -Force; $service.WaitForExit() }
    $service.Dispose()
}
