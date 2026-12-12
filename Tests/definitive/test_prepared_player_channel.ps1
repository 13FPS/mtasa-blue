#!/usr/bin/env pwsh
#requires -Version 7.0
# Compile and exercise the prepared-player channel with no runtime DLLs.
[CmdletBinding()]
param()
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
if ([IntPtr]::Size -ne 8) { throw 'The channel test requires x64 PowerShell.' }
$taskRoot=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$id=(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+[guid]::NewGuid().ToString('N')
$outputRoot=Join-Path $taskRoot ('Build/mta-prepared-player-channel/'+$id)
$scratchRoot=Join-Path $taskRoot ('Build/tmp/prepared-player-channel-'+$id)
[IO.Directory]::CreateDirectory($outputRoot) | Out-Null
[IO.Directory]::CreateDirectory($scratchRoot) | Out-Null
$previousEnvironment=@{}
foreach ($name in @('TEMP','TMP','VCToolsInstallDir','INCLUDE','LIB','LIBPATH','PATH')) {
    $previousEnvironment[$name]=[Environment]::GetEnvironmentVariable($name,'Process')
}
$record=[ordered]@{
    schema='mta_prepared_player_channel_v1';recordedAt=[DateTimeOffset]::Now.ToString('o')
    success=$false;directory=$outputRoot;architecture='x64';sourceHashes=@();sourceUnchanged=$true
    compiler=$null;hostCompile=$null;execution=$null;executable=$null;checks=$null
    scratchDirectory=$scratchRoot;scratchRemoved=$false;failure=$null
    gameLaunched=$false;installationChanged=$false;networkStarted=$false;guiStarted=$false
}
function Sha([string]$Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant() }
function RunOwned([string]$Executable,[string[]]$Arguments,[string]$Name,[int]$DeadlineMs) {
    $stdout=Join-Path $outputRoot ($Name+'.log')
    $stderr=Join-Path $outputRoot ($Name+'-errors.log')
    $command=Join-Path $outputRoot ($Name+'-command.json')
    [ordered]@{executable=$Executable;sha256=(Sha $Executable);arguments=$Arguments;workingDirectory=$scratchRoot;
        deadlineMs=$DeadlineMs;temporaryDirectory=$scratchRoot} | ConvertTo-Json -Depth 4 |
        Set-Content -LiteralPath $command -Encoding utf8NoBOM
    $info=[Diagnostics.ProcessStartInfo]::new()
    $info.FileName=$Executable
    $info.WorkingDirectory=$scratchRoot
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
try {
    $source=Join-Path $PSScriptRoot 'PreparedPlayerChannelTests.cpp'
    $includeRoots=@((Join-Path $taskRoot 'Shared/sdk'),(Join-Path $taskRoot 'Client/sdk'))
    $pending=[Collections.Generic.Queue[string]]::new()
    $pending.Enqueue($source)
    $seen=[Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    while ($pending.Count) {
        $file=[IO.Path]::GetFullPath($pending.Dequeue())
        if (-not $seen.Add($file)) { continue }
        foreach ($include in [regex]::Matches([IO.File]::ReadAllText($file),'(?m)^\s*#\s*include\s*[<"]([^>"\r\n]+)[>"]')) {
            $name=$include.Groups[1].Value
            foreach ($directory in (@([IO.Path]::GetDirectoryName($file))+$includeRoots)) {
                $candidate=Join-Path $directory $name
                if (Test-Path -LiteralPath $candidate -PathType Leaf) { $pending.Enqueue($candidate);break }
            }
        }
    }
    $record.sourceHashes=@((@($seen) + @($PSCommandPath)) | Sort-Object | ForEach-Object {
        [ordered]@{path=[IO.Path]::GetRelativePath($taskRoot,$_).Replace('\','/');sha256=(Sha $_)}
    })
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
    $exe=Join-Path $scratchRoot 'prepared-player-channel.exe'
    $options=@('/nologo','/std:c++17','/EHsc','/W4','/WX','/O2','/MT','/DNOMINMAX','/DWIN32_LEAN_AND_MEAN','/DUNICODE','/D_UNICODE',
        ('/I'+$includeRoots[0]),('/I'+$includeRoots[1]),('/Fo'+(Join-Path $scratchRoot 'host.obj')),('/Fe'+$exe))
    $record.hostCompile=RunOwned $compiler ($options+@($source)) 'host-compile' 60000
    RequireRun $record.hostCompile
    $record.executable=[ordered]@{path=$exe;sha256=(Sha $exe)}
    $record.execution=RunOwned $exe @() 'host' 30000
    RequireRun $record.execution
    $checks=(Get-Content -LiteralPath $record.execution.stdout -Raw).Trim()
    if ($checks -cne 'Passed 72 prepared player channel checks') { throw 'Unexpected channel check count.' }
    $record.checks=72
    foreach ($entry in $record.sourceHashes) {
        $path=Join-Path $taskRoot $entry.path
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
        if ([IO.Path]::GetDirectoryName($verified) -ne $expectedParent -or [IO.Path]::GetFileName($verified) -ne ('prepared-player-channel-'+$id)) {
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
Write-Host $checks
