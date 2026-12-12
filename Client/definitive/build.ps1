#!/usr/bin/env pwsh
# A separate build prevents experimental x64 code from changing the classic MTA solution.
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$repositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$outputDirectory = Join-Path $repositoryRoot 'Build/definitive-online'
$vswherePath = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
if (-not (Test-Path -LiteralPath $vswherePath)) {
    throw 'Visual Studio Installer/vswhere.exe was not found. Install the C++ build tools.'
}
$visualStudioPath = & $vswherePath -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $visualStudioPath) {
    throw 'No Visual Studio installation with the x64 C++ tools was found.'
}
$developerCommand = Join-Path $visualStudioPath 'Common7/Tools/VsDevCmd.bat'
# Capture the configured compiler environment without printing inherited environment values.
$environmentCommand = 'call "{0}" -no_logo -arch=x64 -host_arch=x64 >nul && set' -f $developerCommand
$compilerEnvironment = & $env:ComSpec /d /s /c $environmentCommand
if ($LASTEXITCODE -ne 0) {
    throw 'Could not initialize the Visual Studio x64 compiler environment.'
}
foreach ($environmentEntry in $compilerEnvironment) {
    if ($environmentEntry -match '^([^=]+)=(.*)$') {
        [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
    }
}
New-Item -ItemType Directory -Path $outputDirectory -Force | Out-Null
$compilerPath = Join-Path $env:VCToolsInstallDir 'bin/Hostx64/x64/cl.exe'
if (-not (Test-Path -LiteralPath $compilerPath)) {
    throw 'The selected Visual Studio installation has no x64 compiler.'
}
$commonArguments = @('/nologo', '/std:c++17', '/EHsc', '/W4', '/WX', '/O2', '/DNOMINMAX', '/DWIN32_LEAN_AND_MEAN',
    ('/I' + $PSScriptRoot), ('/I' + (Join-Path $repositoryRoot 'Shared/sdk')))
Push-Location $outputDirectory
try {
    & $compilerPath @commonArguments /c (Join-Path $PSScriptRoot 'TransportClient.cpp') /FoTransportClient.obj
    if ($LASTEXITCODE -ne 0) { throw 'Transport compilation failed.' }
    & $compilerPath @commonArguments (Join-Path $PSScriptRoot 'Probe.cpp') TransportClient.obj /Fede_client_probe.exe /link ws2_32.lib
    if ($LASTEXITCODE -ne 0) { throw 'Client probe compilation failed.' }
    & $compilerPath @commonArguments ('/I' + (Join-Path $repositoryRoot 'Client/sdk')) /DDE_BRIDGE_EXPORTS /LD (Join-Path $PSScriptRoot 'Bridge.cpp') (Join-Path $PSScriptRoot 'CoreStartupReference.cpp') (Join-Path $PSScriptRoot 'NativeFrontendHost.cpp') (Join-Path $PSScriptRoot 'BuildGuard.cpp') (Join-Path $repositoryRoot 'Client/game_de/NativePadReader.cpp') (Join-Path $repositoryRoot 'Client/game_de/NativeImageAccess.cpp') (Join-Path $repositoryRoot 'Client/core/CGameAdapterModule.cpp') TransportClient.obj /Fede_client_bridge.dll /link ws2_32.lib bcrypt.lib user32.lib
    if ($LASTEXITCODE -ne 0) { throw 'Client bridge compilation failed.' }
    # UAL invokes InitializeASI after loading this separate entry. The ASI only
    # starts the existing controller/worker; no Core work belongs in DllMain.
    & $compilerPath @commonArguments /LD (Join-Path $PSScriptRoot 'NativeFrontendASI.cpp') /FeMtaDefinitive.asi /link user32.lib
    if ($LASTEXITCODE -ne 0) { throw 'Native MTA ASI entry compilation failed.' }
    # Export inspection executes no bridge/Core code. Old scalar exports remain
    # unchanged; these distinct names advertise only the completed-Core route.
    $dumpbinPath = Join-Path $env:VCToolsInstallDir 'bin/Hostx64/x64/dumpbin.exe'
    $bridgeExports = & $dumpbinPath /nologo /exports de_client_bridge.dll
    if ($LASTEXITCODE -ne 0) { throw 'Client bridge export inspection failed.' }
    foreach ($name in @('DE_CoreGuiFrontendStartupApiVersion', 'DE_CoreGuiFrontendStartupBegin', 'DE_CoreGuiFrontendStartupCapture', 'DE_CoreGuiFrontendStartupRead',
        'DE_CoreGuiFrontendInputApiVersion', 'DE_CoreGuiFrontendInputBegin', 'DE_CoreGuiFrontendInputCapture', 'DE_CoreGuiFrontendInputRead',
        'DE_CorePersistentFrontendApiVersion', 'DE_CorePersistentFrontendBegin', 'DE_CorePersistentFrontendHeartbeat', 'DE_CorePersistentFrontendCapture',
        'DE_CorePersistentFrontendRead', 'DE_CorePersistentFrontendCaptureLifecycle', 'DE_CorePersistentFrontendReadLifecycle',
        'DE_CoreClockApiVersion','DE_CoreClockBegin','DE_CoreClockCapture','DE_CoreClockRead',
        'DE_CoreClockSetApiVersion','DE_CoreClockSetBegin','DE_CoreClockSetCapture','DE_CoreClockSetRead',
        'DE_CoreApplicationFrameApiVersion','DE_CoreApplicationFrameBegin','DE_CoreApplicationFrameCapture','DE_CoreApplicationFrameRead',
        'DE_CoreStartupObservationApiVersion','DE_CoreStartupObservationBegin','DE_CoreStartupObservationCapture','DE_CoreStartupObservationRead',
        'DE_CoreGuiFrontendStartupApiVersionV2','DE_CoreGuiFrontendStartupBeginV2','DE_CoreGuiFrontendStartupCaptureClockV2',
        'DE_CoreGuiFrontendStartupReadClockV2','DE_CoreGuiFrontendStartupCaptureClockOwnerV2','DE_CoreGuiFrontendStartupReadClockOwnerV2',
        'DE_FrontendRuntimeApiVersionV1','DE_FrontendRuntimeStartV1','DE_FrontendRuntimeCommandV1','DE_FrontendRuntimeHeartbeatV1',
        'DE_FrontendRuntimePollV1','DE_FrontendRuntimeCaptureV1','DE_FrontendRuntimeReadV1',
        'DE_LocalPlayerPublishV1','DE_LocalPlayerDeliveredV1','DE_NativeLocalPlayerGenerationV1',
        'DE_LocalInputRuntimeStartPersistentV1','DE_NativeFrontendStartV1','DE_NativeFrontendStopV1','DE_NativeFrontendReadV1')) {
        if (-not @($bridgeExports | Where-Object { $_ -match ('\s' + [regex]::Escape($name) + '\s*$') }).Count) { throw "Client bridge export missing: $name" }
    }
    # Prepared player operations use the C++ SDK. Keep them out of the
    # scalar script API even if a future declaration changes linkage.
    foreach ($name in @('RequestPreparedPlayer', 'CancelPreparedPlayer', 'ReadPreparedPlayer')) {
        $symbol = [regex]::Escape('?' + $name + '@deonline@@')
        $matchesCpp = @($bridgeExports | Where-Object { $_ -cmatch ('\s' + $symbol + '\S+') })
        if ($matchesCpp.Count -ne 1) { throw "Expected one C++ bridge export for deonline::$name." }
    }
    if (@($bridgeExports | Where-Object { $_ -cmatch '\s\w*PreparedPlayer\w*\s*$' }).Count) {
        throw 'Prepared player controls must not be exported as script functions.'
    }
    $asiExports = & $dumpbinPath /nologo /exports MtaDefinitive.asi
    if ($LASTEXITCODE -ne 0 -or -not @($asiExports | Where-Object { $_ -match '\sInitializeASI\s*$' }).Count) { throw 'Native MTA ASI export inspection failed.' }
    & $compilerPath @commonArguments (Join-Path $repositoryRoot 'Tests/definitive/ProtocolTests.cpp') /Fede_protocol_tests.exe
    if ($LASTEXITCODE -ne 0) { throw 'Protocol test compilation failed.' }
    & ./de_protocol_tests.exe
    if ($LASTEXITCODE -ne 0) { throw 'Protocol tests failed.' }
} finally {
    Pop-Location
}
Write-Host "Built standalone x64 client components in $outputDirectory"
