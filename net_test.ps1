$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot
if (Test-Path 'D:\msys64\ucrt64\bin\gcc.exe') {
    $env:Path = "D:\msys64\ucrt64\bin;" + $env:Path
}
gcc -std=c11 -O2 net_test.c game.c ai.c net.c -o net_test.exe -lgdi32 -lwinmm -lws2_32 -liphlpapi
if ($LASTEXITCODE) { throw "Build failed" }
$server = Start-Process .\net_test.exe -ArgumentList host -WorkingDirectory $PSScriptRoot -WindowStyle Hidden -PassThru
Start-Sleep -Milliseconds 450
if ($server.HasExited) { throw "Host stopped. Check TCP port 39119." }
.\net_test.exe guest
$clientResult = $LASTEXITCODE
if (!$server.WaitForExit(12000) -or $server.ExitCode -ne 0 -or $clientResult -ne 0) {
    throw "Network test failed host=$($server.ExitCode) client=$clientResult"
}
Write-Output "PASS two processes, loopback TCP 39119"
