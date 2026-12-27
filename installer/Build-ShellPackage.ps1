param(
    [Parameter(Mandatory)][string]$Stage,
    [Parameter(Mandatory)][string]$Work
)
$ErrorActionPreference = 'Stop'
$makeAppx = Get-Command makeappx.exe -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source
if (-not $makeAppx) {
    $kits = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits/10/bin'
    $makeAppx = Get-ChildItem -Path "$kits/10.*/x64/makeappx.exe" -File |
        Sort-Object { [version]$_.Directory.Parent.Name } -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $makeAppx) { throw 'Windows SDK MakeAppx.exe is required for the Windows 11 context menu.' }

# Only the identity, COM declarations and logos go into the sparse MSIX.
# The installed application and shell DLL are resolved via ExternalLocation.
$shell = Join-Path $Work 'shell'
$assets = Join-Path $shell 'Assets'
New-Item -ItemType Directory -Path $assets -Force | Out-Null
foreach ($logo in 'StoreLogo.png','Square44x44Logo.png','Square150x150Logo.png') {
    Copy-Item -LiteralPath (Join-Path $Stage "Assets/$logo") -Destination $assets
}
[xml]$manifest = Get-Content -LiteralPath (Join-Path $Stage 'AppxManifest.xml') -Raw
$manifest.Package.Identity.Publisher = 'CN=7ZipContext, OID.2.25.311729368913984317654407730594956997722=1'
$manifest.Package.Applications.Application.VisualElements.AppListEntry = 'none'
$manifest.Save((Join-Path $shell 'AppxManifest.xml'))
& $makeAppx pack /d $shell /p (Join-Path $Stage 'NestZipShell.msix') /nv /o
if ($LASTEXITCODE -ne 0) { throw 'Could not build the NestZip shell package.' }
