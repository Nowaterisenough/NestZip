param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$InstallDir = 'build/ci-install',
    [string]$OutputDir = 'build/release-packages',
    [string]$BuildDirectory = 'build',
    [switch]$LocalBuild
)
$ErrorActionPreference = 'Stop'
if ($Version -notmatch '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$') { throw 'Expected a three-part numeric version.' }
$numericVersion = [version]$Version
if ($numericVersion.Major -gt 255 -or $numericVersion.Minor -gt 255 -or $numericVersion.Build -gt 65535) { throw 'Version exceeds supported limits.' }
$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$buildInfo = Get-Content -LiteralPath (Join-Path $BuildDirectory 'toolchain-info.json') -Raw | ConvertFrom-Json
if ($buildInfo.toolchain -ne 'ucrt' -or $buildInfo.compilerId -ne 'GNU' -or -not $buildInfo.compilerVersion -or $buildInfo.qtVersion -notmatch '^6\.12\.') {
    throw 'Build metadata does not match the GCC UCRT64 or Qt 6.12.'
}
$install = (Resolve-Path -LiteralPath $InstallDir).Path
$output = [IO.Path]::GetFullPath($OutputDir)
if ($output -eq $install -or $output.StartsWith($install.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Package output must be outside the installed runtime directory.' }
if ((Get-Item -LiteralPath $install).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Installed runtime directory must not be a link.' }
if ((Test-Path -LiteralPath $output) -and @(Get-ChildItem -LiteralPath $output -Force).Count) { throw 'Package output directory must be empty.' }
$work = Join-Path (Split-Path -Parent $output) ('packaging-' + [guid]::NewGuid().ToString('N'))
$stage = Join-Path $work 'stage'
New-Item -ItemType Directory -Path $output,$stage -Force | Out-Null

foreach ($item in Get-ChildItem -LiteralPath $install -Recurse -Force) {
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Installed runtime must not contain links.' }
    if ($item.PSIsContainer -or $item.Extension -in '.pdb','.pfx','.log' -or $item.Name -like '*.previous-*.exe' -or $item.Name -like '*.full-test-*.exe') { continue }
    $relative = [IO.Path]::GetRelativePath($install, $item.FullName)
    # Incremental cmake --install can leave the previous release's binaries behind.
    if ($relative -in '7ZipContextApp.exe','7ZipContext.dll','licenses\7ZipContext-MIT.txt') { continue }
    if ($relative -match '(^|[\\/])\.7zipcontext-' -or $relative -eq 'update-manifest.json') { continue }
    $destination = Join-Path $stage $relative
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($destination)) | Out-Null
    Copy-Item -LiteralPath $item.FullName -Destination $destination
}
foreach ($script in 'register.ps1','unregister.ps1','Uninstall-NestZip.ps1') {
    Copy-Item -LiteralPath (Join-Path $repository "installer/$script") -Destination (Join-Path $stage $script) -Force
}
$required = @('NestZip.exe','NestZipShell.dll','Apply-Update.ps1','Qt6Core.dll','Qt6Gui.dll','Qt6Widgets.dll','Qt6Network.dll','Qt6Svg.dll','plugins/platforms/qwindows.dll','AppxManifest.xml','Assets/icon.png','Assets/icon.ico','Assets/StoreLogo.png','Assets/Square44x44Logo.png','Assets/Square150x150Logo.png')
foreach ($relative in $required) {
    if (-not (Test-Path -LiteralPath (Join-Path $stage $relative) -PathType Leaf)) { throw "Missing release runtime file: $relative" }
}
if ([Diagnostics.FileVersionInfo]::GetVersionInfo((Join-Path $stage 'NestZip.exe')).ProductVersion -ne $Version) { throw 'Executable version differs from the package version. Configure CMake with -D7ZIPCONTEXT_VERSION first.' }
$manifestPath = Join-Path $stage 'AppxManifest.xml'
[xml]$manifest = Get-Content -LiteralPath $manifestPath -Raw
if ($manifest.Package.Applications.Application.Executable -ne 'NestZip.exe' -or
    $manifest.SelectSingleNode("//*[local-name()='Class']").GetAttribute('Path') -ne 'NestZipShell.dll') {
    throw 'Shell registration does not match the packaged application.'
}
$manifest.SelectSingleNode("/*[local-name()='Package']/*[local-name()='Identity']").SetAttribute('Version', "$Version.0")
$manifest.Save($manifestPath)
& (Join-Path $repository 'installer/Build-ShellPackage.ps1') -Stage $stage -Work $work
$licenses = Join-Path $stage 'licenses'
New-Item -ItemType Directory -Path $licenses -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $repository 'LICENSE') -Destination (Join-Path $licenses 'NestZip-MIT.txt')
foreach ($name in 'License.txt','copying.txt','unRarLicense.txt') {
    Copy-Item -LiteralPath (Join-Path $repository "3rd/7zip/DOC/$name") -Destination (Join-Path $licenses "7zip-$name")
}
$updateFiles = @(Get-ChildItem -LiteralPath $stage -File -Recurse | Sort-Object FullName | ForEach-Object {
    [ordered]@{ path = [IO.Path]::GetRelativePath($stage,$_.FullName).Replace('\','/'); size = $_.Length; sha256 = (Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant() }
})
$updateManifest = [ordered]@{ format = 1; version = $Version; architecture = 'x64'; toolchain = 'ucrt'; files = $updateFiles }
[IO.File]::WriteAllText((Join-Path $stage 'update-manifest.json'),($updateManifest | ConvertTo-Json -Depth 5),[Text.UTF8Encoding]::new($false))

$commit = git -C $repository rev-parse HEAD
if ($LASTEXITCODE) { throw 'Cannot determine the source revision.' }
$changes = @(git -C $repository status --porcelain)
if ($LASTEXITCODE -or ($changes.Count -and -not $LocalBuild)) {
    throw 'Release packages require a clean source checkout.'
}

& python (Join-Path $repository 'installer/pack_runtime.py') $stage $work
if ($LASTEXITCODE -ne 0) { throw 'Cannot compress the NestZip runtime.' }

$launcher = Join-Path $output 'NestZip-windows-x64.exe'
$resource = Join-Path $work 'NestZip.rc'
$versionInfo = Get-Content -LiteralPath (Join-Path $BuildDirectory 'generated/AppVersion.rc') -Raw
$versionInfo.Replace('NestZip.exe', 'NestZip-windows-x64.exe') | Set-Content -LiteralPath $resource -Encoding utf8
Get-Content -LiteralPath (Join-Path $work 'Runtime.rc') -Raw | Add-Content -LiteralPath $resource -Encoding utf8
$manifestFile = (Join-Path $repository 'installer/NestZip.manifest').Replace('\','/')
'1 24 "' + $manifestFile + '"' | Add-Content -LiteralPath $resource -Encoding utf8
$resources = Join-Path $work 'runtime.o'
& windres.exe --codepage=65001 -i $resource -o $resources -O coff
if ($LASTEXITCODE) { throw 'Cannot bundle the NestZip runtime.' }
$sevenZip = Join-Path $repository '3rd/7zip/C'
$decoder = Join-Path $work 'LzmaDec.o'
& gcc.exe -O2 -c (Join-Path $sevenZip 'LzmaDec.c') -o $decoder
if ($LASTEXITCODE) { throw 'Cannot compile the 7-Zip LZMA decoder.' }
$libs = '-lbcrypt','-lcomctl32','-lversion','-lshell32','-lole32','-ladvapi32','-luser32','-luuid'
$bootstrap = Join-Path $repository 'installer/NestZip.cpp'
& g++.exe -std=c++17 -O2 -static -s -mwindows -municode -DUNICODE -D_UNICODE "-I$sevenZip" "-I$work" $bootstrap $decoder $resources -o $launcher @libs
if ($LASTEXITCODE -or [Diagnostics.FileVersionInfo]::GetVersionInfo($launcher).ProductVersion -ne $Version) {
    throw 'GCC launcher build failed.'
}
$smokeDirectory = Join-Path $work 'runtime-check'
New-Item -ItemType Directory -Path $smokeDirectory | Out-Null
$savedPath = $env:PATH
try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $extract = Start-Process -FilePath $launcher -ArgumentList '--extract-update' -WorkingDirectory $smokeDirectory -WindowStyle Hidden -PassThru
    if (-not $extract.WaitForExit(60000)) { $extract.Kill(); throw 'Runtime extraction timed out.' }
    if ($extract.ExitCode) { throw "Runtime extraction failed: $($extract.ExitCode)" }
    foreach ($item in $updateFiles) {
        if ((Get-FileHash -LiteralPath (Join-Path $smokeDirectory $item.path)).Hash -ne $item.sha256) {
            throw "Bundled file differs from staging: $($item.path)"
        }
    }
    $process = Start-Process -FilePath (Join-Path $smokeDirectory 'NestZip.exe') -ArgumentList '--smoke-test' -WorkingDirectory $smokeDirectory -WindowStyle Hidden -PassThru
    if (-not $process.WaitForExit(20000)) { $process.Kill(); throw 'Application smoke test timed out.' }
    if ($process.ExitCode) { throw "Application smoke test failed: $($process.ExitCode)" }
} finally { $env:PATH = $savedPath }

if (-not $LocalBuild) {
    [ordered]@{
        version = $Version; commit = $commit; architecture = 'x64'; toolchain = 'ucrt'
        qtVersion = $buildInfo.qtVersion; compilerId = 'GNU'; compilerVersion = $buildInfo.compilerVersion
        runtimeFiles = $updateFiles.Count; smokeTest = 'passed'
    } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $output 'build-info.json') -Encoding utf8
    $checksums = foreach ($name in 'NestZip-windows-x64.exe','build-info.json') {
        (Get-FileHash -LiteralPath (Join-Path $output $name)).Hash.ToLowerInvariant() + '  ' + $name
    }
    $checksums | Set-Content -LiteralPath (Join-Path $output 'SHA256SUMS.txt') -Encoding ascii
}
Get-ChildItem -LiteralPath $output -File | Select-Object Name,Length
