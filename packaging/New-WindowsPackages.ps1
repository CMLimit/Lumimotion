[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $PayloadDirectory,
    [Parameter(Mandatory)] [string] $Version,
    [Parameter(Mandatory)] [string] $Makensis,
    [Parameter(Mandatory)] [string] $OutputDirectory,
    [Parameter(Mandatory)] [string] $WorkDirectory
)

$ErrorActionPreference = 'Stop'
if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw 'Specify a version in major.minor.patch form.' }
$payload = (Resolve-Path -LiteralPath $PayloadDirectory).Path
$compiler = (Resolve-Path -LiteralPath $Makensis).Path
$program = Get-Item -LiteralPath (Join-Path $payload 'lumimotion.exe')
if ($program.VersionInfo.ProductVersion -ne $Version) {
    throw "Payload version $($program.VersionInfo.ProductVersion) does not match $Version."
}
if ($program.VersionInfo.Comments -notmatch '^MSVC \d+, Qt \d+\.\d+\.\d+$') {
    throw 'Build a fresh executable so its Windows version resource records the build toolchain.'
}
if ($program.VersionInfo.Comments -eq 'MSVC 1950, Qt 6.8.3') {
    throw 'This toolchain combination can crash when opening projects. Rebuild with MSVC v143 before packaging.'
}

$output = (New-Item -ItemType Directory -Path $OutputDirectory -Force).FullName
$work = (New-Item -ItemType Directory -Path $WorkDirectory -Force).FullName
if ($work.StartsWith($payload + '\', [StringComparison]::OrdinalIgnoreCase) -or $work -eq $payload) {
    throw 'Keep generated package files outside the installer payload.'
}

$items = @(Get-ChildItem -LiteralPath $payload -Recurse -Force)
$files = [System.Collections.Generic.List[string]]::new()
$folders = [System.Collections.Generic.List[string]]::new()
foreach ($item in $items) {
    $path = $item.FullName.Substring($payload.Length + 1)
    if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $path -match '["$\r\n]') {
        throw "Unsupported payload path: $path"
    }
    if ($item.PSIsContainer) { $folders.Add($path) }
    else { $files.Add($path) }
}
if ($files -contains 'Uninstall.exe') { throw 'The installer generates its own uninstaller.' }

$plan = Join-Path $work 'payload-plan.nsh'
$manifest = Join-Path $work 'uninstall-payload.nsh'
$utf8 = [Text.UTF8Encoding]::new($false)
$folderOrder = @($folders | Sort-Object { $_.Length })
$planLines = @(
    '!macro VisitPayloadDirs Operation'
    $folderOrder | ForEach-Object { '!insertmacro ${{Operation}} "{0}"' -f $_ }
    '!macroend'
    '!macro VisitPayloadFiles Operation'
    $files | Sort-Object | ForEach-Object { '!insertmacro ${{Operation}} "{0}"' -f $_ }
    '!macroend'
)
[IO.File]::WriteAllLines($plan, [string[]]$planLines, $utf8)
$removeLines = @(
    $files | ForEach-Object { 'Delete "$INSTDIR\{0}"' -f $_ }
    $folders | Sort-Object { $_.Length } -Descending | ForEach-Object { 'RMDir "$INSTDIR\{0}"' -f $_ }
)
[IO.File]::WriteAllLines($manifest, [string[]]$removeLines, $utf8)

$prefix = "LumiMotion-$Version-windows-x64"
$setup = Join-Path $work "$prefix-setup.exe"
$portable = Join-Path $work "$prefix-portable.zip"
$compilerArgs = @(
    '/V2', '/INPUTCHARSET', 'UTF8', "/DAPP_VERSION=$Version", "/DPAYLOAD_DIR=$payload", "/DSETUP_FILE=$setup",
    "/DPAYLOAD_PLAN=$plan", "/DUNINSTALL_MANIFEST=$manifest", (Join-Path $PSScriptRoot 'LumiMotion.nsi')
)
& $compiler @compilerArgs
if ($LASTEXITCODE -ne 0) { throw "NSIS failed with exit code $LASTEXITCODE." }

& tar.exe -a -cf $portable -C (Split-Path -Parent $payload) (Split-Path -Leaf $payload)
if ($LASTEXITCODE -ne 0) { throw "ZIP creation failed with exit code $LASTEXITCODE." }
foreach ($artifact in @($setup, $portable)) {
    Move-Item -LiteralPath $artifact -Destination $output -Force
    Get-Item -LiteralPath (Join-Path $output (Split-Path -Leaf $artifact))
}
