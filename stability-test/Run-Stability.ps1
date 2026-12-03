param(
    [ValidateRange(3, 86400)]
    [int]$Seconds = 7200,
    [string]$Executable = (Join-Path $PSScriptRoot 'build-release\lumi_stability.exe'),
    [string]$Qt = (Join-Path $env:USERPROFILE '.local\devtools\Qt\6.8.3\msvc2022_64'),
    [switch]$Prepare,
    [string]$RunName = (Get-Date -Format 'yyyyMMdd-HHmmss')
)

$ErrorActionPreference = 'Stop'
$Executable = (Resolve-Path -LiteralPath $Executable).Path
$Qt = (Resolve-Path -LiteralPath $Qt).Path
$env:PATH = "$(Join-Path $Qt 'bin');$env:PATH"
$env:QT_QPA_PLATFORM_PLUGIN_PATH = Join-Path $Qt 'plugins\platforms'
$env:QML_IMPORT_PATH = Join-Path $Qt 'qml'
$env:QT_QPA_PLATFORM = 'windows'
$env:QSG_RHI_BACKEND = 'd3d11'
$addon = Join-Path $PSScriptRoot 'qt-addons\6.8.3\msvc2022_64\plugins'
if (Test-Path -LiteralPath $addon) { $env:QT_PLUGIN_PATH = "$addon;$env:QT_PLUGIN_PATH" }

$project = Join-Path $PSScriptRoot 'two-hour.luma'
if ($Prepare -or !(Test-Path -LiteralPath $project)) {
    & $Executable --prepare $PSScriptRoot
    if ($LASTEXITCODE -ne 0) { throw "Fixture preparation failed ($LASTEXITCODE)." }
}
if ($RunName -notmatch '^[A-Za-z0-9][A-Za-z0-9_-]*$') { throw 'Invalid run folder name.' }
$output = Join-Path $PSScriptRoot "runs\$RunName"
New-Item -ItemType Directory -Path $output | Out-Null
$launch = @{
    FilePath = $Executable
    ArgumentList = ('--run "{0}" "{1}" {2}' -f $PSScriptRoot, $output, $Seconds)
    WorkingDirectory = $PSScriptRoot
    WindowStyle = 'Normal'
    RedirectStandardOutput = Join-Path $output 'stdout.log'
    RedirectStandardError = Join-Path $output 'stderr.log'
    PassThru = $true
}
$process = Start-Process @launch
@{ pid = $process.Id; startedUtc = [DateTime]::UtcNow.ToString('o'); seconds = $Seconds } |
    ConvertTo-Json | Set-Content -LiteralPath (Join-Path $output 'process.json') -Encoding utf8
Write-Output $output
$process.WaitForExit()
@{ exitCode = $process.ExitCode; finishedUtc = [DateTime]::UtcNow.ToString('o') } |
    ConvertTo-Json | Set-Content -LiteralPath (Join-Path $output 'exit.json') -Encoding utf8
exit $process.ExitCode
