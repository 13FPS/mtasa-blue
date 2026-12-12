#!/usr/bin/env pwsh
#requires -Version 7.0
# Run the retained Core DLL offline against either the release game_de or a
# separately certified constructor fixture. No installed game files are used.
[CmdletBinding()]
param(
    [string]$BuildRoot=(Join-Path $PSScriptRoot '../../Build/definitive-recovery/de-prepared-player-20261212'),
    [string]$StartupReceipt=(Join-Path $PSScriptRoot '../../Build/mta-core-frontend-startup-host/20261208-223041-0b359bf605c645bdb2fd97d445a4187e/test-result.json'),
    [string]$ProviderReceipt
)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
if ([IntPtr]::Size -ne 8) { throw 'The DLL host requires x64 PowerShell.' }
$taskRoot=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$id=(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+[guid]::NewGuid().ToString('N')
$outputRoot=Join-Path $taskRoot ('Build/mta-prepared-player-runtime-host/'+$id)
$scratchRoot=Join-Path $taskRoot ('Build/tmp/prepared-player-'+$id)
$game=Join-Path $scratchRoot 'Win64'
$root=Join-Path $game 'CLEO/de-online'
[IO.Directory]::CreateDirectory($outputRoot) | Out-Null
[IO.Directory]::CreateDirectory($root) | Out-Null
$previousEnvironment=@{}
foreach ($name in @('TEMP','TMP','VCToolsInstallDir','INCLUDE','LIB','LIBPATH','PATH')) {
    $previousEnvironment[$name]=[Environment]::GetEnvironmentVariable($name,'Process')
}
$record=[ordered]@{
    schema='mta_prepared_player_runtime_host_v1';recordedAt=[DateTimeOffset]::Now.ToString('o')
    success=$false;directory=$outputRoot;architecture='x64';sourceHashes=@();sourceUnchanged=$true
    variant=if ($ProviderReceipt) {'controlled'} else {'release'}
    receipts=@();artifacts=@();compiler=$null;hostCompile=$null;execution=$null;executable=$null;checks=$null
    scratchDirectory=$scratchRoot;scratchRemoved=$false;failure=$null
    gameLaunched=$false;installationChanged=$false;networkStarted=$false;guiStarted=$false
}
function Sha([string]$Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant() }
function RunOwned([string]$Executable,[string[]]$Arguments,[string]$Name,[int]$DeadlineMs) {
    $stdout=Join-Path $outputRoot ($Name+'.log')
    $stderr=Join-Path $outputRoot ($Name+'-errors.log')
    $command=Join-Path $outputRoot ($Name+'-command.json')
    [ordered]@{executable=$Executable;sha256=(Sha $Executable);arguments=$Arguments;workingDirectory=$game;
        deadlineMs=$DeadlineMs;temporaryDirectory=$scratchRoot} | ConvertTo-Json -Depth 4 |
        Set-Content -LiteralPath $command -Encoding utf8NoBOM
    $info=[Diagnostics.ProcessStartInfo]::new()
    $info.FileName=$Executable
    $info.WorkingDirectory=$game
    $info.UseShellExecute=$false
    $info.CreateNoWindow=$true
    $info.RedirectStandardOutput=$true
    $info.RedirectStandardError=$true
    $info.Environment['TEMP']=$scratchRoot
    $info.Environment['TMP']=$scratchRoot
    foreach ($argument in $Arguments) { $info.ArgumentList.Add($argument) }
    $process=[Diagnostics.Process]::new()
    $process.StartInfo=$info
    try {
        if (-not $process.Start()) { throw "Could not start owned $Name process." }
        $readOut=$process.StandardOutput.ReadToEndAsync()
        $readErr=$process.StandardError.ReadToEndAsync()
        $timedOut=-not $process.WaitForExit($DeadlineMs)
        if ($timedOut) {
            $process.Kill($true)
            if (-not $process.WaitForExit(10000)) { throw "Owned $Name process did not terminate after timeout." }
        }
        [IO.File]::WriteAllText($stdout,$readOut.GetAwaiter().GetResult(),[Text.UTF8Encoding]::new($false))
        [IO.File]::WriteAllText($stderr,$readErr.GetAwaiter().GetResult(),[Text.UTF8Encoding]::new($false))
        [ordered]@{name=$Name;command=$command;commandSha256=(Sha $command);exitCode=$process.ExitCode;timedOut=$timedOut;
            stdout=$stdout;stderr=$stderr;stdoutSha256=(Sha $stdout);stderrSha256=(Sha $stderr)}
    } finally { $process.Dispose() }
}
function RequireRun($Run) {
    if ($Run.timedOut -or $Run.exitCode -ne 0) { throw "Owned $($Run.name) failed. See $($Run.stdout)" }
}
function ReadReceipt([string]$Path) {
    $file=(Resolve-Path -LiteralPath $Path).Path
    $record.receipts+=[ordered]@{path=$file;sha256=(Sha $file)}
    Get-Content -LiteralPath $file -Raw | ConvertFrom-Json
}
function StageLibrary([string]$Source,[string]$Hash,[string]$Name) {
    if ((Sha $Source) -ne $Hash) { throw "Receipt mismatch for $Source" }
    $staged=Join-Path $root $Name
    Copy-Item -LiteralPath $Source -Destination $staged
    if ((Sha $staged) -ne $Hash) { throw "Staged $Name differs from its receipt." }
    $record.artifacts+=[ordered]@{source=$Source;staged=$staged;sha256=$Hash.ToLowerInvariant();bytes=(Get-Item -LiteralPath $staged).Length}
}
function StageRelease([string]$Project,[string]$Directory,[string]$Name) {
    $build=Join-Path $BuildRoot $Directory
    $info=ReadReceipt (Join-Path $build 'result.json')
    $expected=(Resolve-Path -LiteralPath (Join-Path $build ('output/'+$Name))).Path
    if ($info.project -ne $Project -or $info.configuration -ne 'Release|x64' -or $info.path -ne $expected) {
        throw "Unexpected $Project build receipt."
    }
    StageLibrary $expected $info.sha256 $Name
}
try {
    StageRelease 'Client Core' 'Client-Core-x64' 'core.dll'
    if ($ProviderReceipt) {
        $provider=ReadReceipt $ProviderReceipt
        if ($provider.success -ne $true -or $provider.schema -ne 'mta_core_constructor_preparation_owner_test_v1' -or $provider.providers[0].mode -ne 1) {
            throw 'The controlled backend requires a successful mode 1 constructor provider receipt.'
        }
        $stats=@($provider.sourceHashes | Where-Object { $_.path -eq 'Tests/definitive/ConstructorFixtureStats.h' })
        if ($stats.Count -ne 1 -or $stats[0].sha256 -ne (Sha (Join-Path $PSScriptRoot 'ConstructorFixtureStats.h'))) {
            throw 'The host and controlled provider must use the same fixture ABI.'
        }
        StageLibrary $provider.providers[0].path $provider.providers[0].sha256 'game_de.dll'
    } else {
        StageRelease 'Game DE' 'Game-DE-x64' 'game_de.dll'
    }
    $startup=ReadReceipt $StartupReceipt
    if ($startup.success -ne $true) { throw 'The startup host receipt did not pass.' }
    foreach ($dll in @('xmll.dll','pthread.dll')) {
        $match=@($startup.artifacts | Where-Object { $_.case -eq 'runtime' -and [IO.Path]::GetFileName($_.staged) -eq $dll })
        if ($match.Count -ne 1) { throw "Missing or ambiguous startup runtime dependency $dll" }
        StageLibrary $match[0].staged $match[0].sha256 $dll
    }

    $source=Join-Path $PSScriptRoot 'PreparedPlayerRuntimeHostTests.cpp'
    $config=Join-Path $taskRoot 'Client/definitive/coreconfig.xml'
    $locale=Join-Path $taskRoot 'Shared/data/MTA San Andreas/MTA/locale/en_US/client.pot'
    $includeRoots=@((Join-Path $taskRoot 'Shared/sdk'),(Join-Path $taskRoot 'Client/sdk'))
    $pending=[Collections.Generic.Queue[string]]::new()
    $pending.Enqueue($source)
    $seen=[Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    while ($pending.Count) {
        $file=[IO.Path]::GetFullPath($pending.Dequeue())
        if (-not $seen.Add($file)) { continue }
        foreach ($include in [regex]::Matches([IO.File]::ReadAllText($file),'(?m)^\s*#\s*include\s*[<"]([^>"\r\n]+)[>"]')) {
            $name=$include.Groups[1].Value
            if (-not $ProviderReceipt -and $name -eq 'PreparedPlayerRuntimeSuccess.h') { continue }
            foreach ($directory in (@([IO.Path]::GetDirectoryName($file))+$includeRoots)) {
                $candidate=Join-Path $directory $name
                if (Test-Path -LiteralPath $candidate -PathType Leaf) { $pending.Enqueue($candidate);break }
            }
        }
    }
    $record.sourceHashes=@((@($seen) + @($PSCommandPath,$config,$locale)) | Sort-Object | ForEach-Object {
        [ordered]@{path=[IO.Path]::GetRelativePath($taskRoot,$_).Replace('\','/');sha256=(Sha $_)}
    })
    foreach ($directory in @('mta/config','mta/locale/en_US','mta/logs')) {
        [IO.Directory]::CreateDirectory((Join-Path $root $directory)) | Out-Null
    }
    Copy-Item -LiteralPath $config -Destination (Join-Path $root 'mta/config/coreconfig.xml')
    Copy-Item -LiteralPath $locale -Destination (Join-Path $root 'mta/locale/en_US/client.pot')
    [IO.File]::WriteAllText((Join-Path $root 'KeyboardMappings.cfg'),('49 HID_MAPPING_PED_MOVE_Y 1 -1'+[Environment]::NewLine),[Text.Encoding]::ASCII)

    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $visualStudio=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $visualStudio) { throw 'Visual Studio native tools are required.' }
    [Environment]::SetEnvironmentVariable('TEMP',$scratchRoot,'Process')
    [Environment]::SetEnvironmentVariable('TMP',$scratchRoot,'Process')
    $developerCommand=Join-Path $visualStudio 'Common7/Tools/VsDevCmd.bat'
    $environmentCommand='call "{0}" -no_logo -arch=x64 -host_arch=x64 >nul && set' -f $developerCommand
    $compilerEnvironment=& $env:ComSpec /d /s /c $environmentCommand
    if ($LASTEXITCODE -ne 0) { throw 'Could not initialize the x64 compiler environment.' }
    foreach ($entry in $compilerEnvironment) {
        if ($entry -match '^([^=]+)=(.*)$' -and $previousEnvironment.ContainsKey($Matches[1])) {
            [Environment]::SetEnvironmentVariable($Matches[1],$Matches[2],'Process')
        }
    }
    $compiler=Join-Path $env:VCToolsInstallDir 'bin/Hostx64/x64/cl.exe'
    $linker=Join-Path $env:VCToolsInstallDir 'bin/Hostx64/x64/link.exe'
    $record.compiler=[ordered]@{path=$compiler;sha256=(Sha $compiler);linker=$linker;linkerSha256=(Sha $linker)}
    # Core selects the DE frontend by process name. This disposable test host
    # is compiled here from the fixture alone and never uses a game executable.
    $exe=Join-Path $game 'SanAndreas.exe'
    $options=@('/nologo','/std:c++17','/EHsc','/W4','/WX','/O2','/MT','/DNOMINMAX','/DWIN32_LEAN_AND_MEAN',
        ('/I'+$includeRoots[0]),('/I'+$includeRoots[1]),('/Fo'+(Join-Path $scratchRoot 'host.obj')),('/Fe'+$exe))
    if ($ProviderReceipt) { $options+='/DMTA_TEST_PREPARED_PLAYER_PROVIDER' }
    $record.hostCompile=RunOwned $compiler ($options+@($source)) 'host-compile' 60000
    RequireRun $record.hostCompile
    $record.executable=[ordered]@{path=$exe;sha256=(Sha $exe)}
    $record.execution=RunOwned $exe @() 'host' 30000
    RequireRun $record.execution
    $lines=Get-Content -LiteralPath $record.execution.stdout
    $markers=@('Core prepared player lifecycle completed')
    if ($ProviderReceipt) {
        $markers+=@('Controlled Core prepared player handoff completed','Controlled Core pending player shutdown preserved')
    } else {
        $markers+=@('Core prepared player argument and thread checks completed','Release Core unbound player and sample checks completed')
    }
    foreach ($marker in $markers) {
        if ($lines -cnotcontains $marker) { throw "Missing runtime marker $marker" }
    }
    if ($lines[-1] -cnotmatch '^Passed ([1-9][0-9]*) prepared player runtime host checks$') { throw 'Host did not report completed checks.' }
    $record.checks=[int]$Matches[1]
    $expectedChecks=if ($ProviderReceipt) { 30 } else { 72 }
    if ($record.checks -ne $expectedChecks) { throw "Expected $expectedChecks checks, got $($record.checks)." }
    foreach ($artifact in $record.artifacts) {
        if ((Sha $artifact.staged) -ne $artifact.sha256 -or (Sha $artifact.source) -ne $artifact.sha256) { throw "Library changed during test $($artifact.source)" }
    }
    foreach ($entry in $record.sourceHashes + $record.receipts) {
        $path=if ([IO.Path]::IsPathRooted($entry.path)) { $entry.path } else { Join-Path $taskRoot $entry.path }
        if ((Sha $path) -ne $entry.sha256) { $record.sourceUnchanged=$false;throw "Test input changed $path" }
    }
    $record.success=$true
} catch {
    $record.failure=$_.Exception.Message
} finally {
    foreach ($key in $previousEnvironment.Keys) { [Environment]::SetEnvironmentVariable($key,$previousEnvironment[$key],'Process') }
    try {
        $verified=(Resolve-Path -LiteralPath $scratchRoot).Path
        $expectedParent=(Resolve-Path -LiteralPath (Join-Path $taskRoot 'Build/tmp')).Path
        if ([IO.Path]::GetDirectoryName($verified) -ne $expectedParent -or [IO.Path]::GetFileName($verified) -ne ('prepared-player-'+$id)) {
            throw 'Unexpected scratch directory.'
        }
        Remove-Item -LiteralPath $verified -Force -Recurse
        $record.scratchRemoved=-not (Test-Path -LiteralPath $verified)
        if (-not $record.scratchRemoved) { throw 'Scratch directory still exists.' }
    } catch { $record.success=$false;$record.failure+=' '+$_.Exception.Message }
    $result=Join-Path $outputRoot 'test-result.json'
    $record | ConvertTo-Json -Depth 7 | Set-Content -LiteralPath $result -Encoding utf8NoBOM
    Write-Host $result
}
if (-not $record.success) { throw $record.failure }
Write-Host "Passed $($record.checks) prepared player runtime host checks ($($record.variant))"
