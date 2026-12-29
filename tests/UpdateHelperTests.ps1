param(
    [Parameter(Mandatory = $true)][string]$Installer,
    [Parameter(Mandatory = $true)][string]$FailureExecutable
)
$ErrorActionPreference = 'Stop'
$valid = (Resolve-Path -LiteralPath $Installer).Path
$failureFixture = (Resolve-Path -LiteralPath $FailureExecutable).Path
$repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$root = Join-Path $repository ('build/update-helper-tests-' + [guid]::NewGuid().ToString('N'))
$target = Join-Path $root 'application'
$stage = Join-Path $root 'release'
New-Item -ItemType Directory -Path $root,$target,$stage | Out-Null
Copy-Item -LiteralPath $valid,$failureFixture -Destination $root
$valid = Join-Path $root (Split-Path -Leaf $valid)
$failureFixture = Join-Path $root (Split-Path -Leaf $failureFixture)
$powershell = Join-Path $env:SystemRoot 'System32/WindowsPowerShell/v1.0/powershell.exe'
$helper = Join-Path $repository 'scripts/Apply-Update.ps1'
$version = [Diagnostics.FileVersionInfo]::GetVersionInfo($valid).ProductVersion
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw 'Runtime must have a release version resource.' }
$extract = Start-Process -FilePath $valid -ArgumentList '--extract-update' -WorkingDirectory $stage -PassThru -WindowStyle Hidden
if (-not $extract.WaitForExit(60000) -or $extract.ExitCode) { throw 'Cannot extract the native installer.' }
$referenceHash = (Get-FileHash -LiteralPath (Join-Path $stage 'NestZip.exe')).Hash
$utf8 = [Text.UTF8Encoding]::new($false)
function Write-Text([string]$Path,[string]$Text) { [IO.File]::WriteAllText($Path,$Text,$utf8) }
function Assert([bool]$Condition,[string]$Message) { if (-not $Condition) { throw $Message } }
function Write-Manifest([string]$Directory,[string]$ReleaseVersion) {
    $files = @(Get-ChildItem -LiteralPath $Directory -File -Recurse | Where-Object Name -NE 'update-manifest.json' | ForEach-Object {
        [ordered]@{ path = $_.FullName.Substring($Directory.Length+1).Replace('\','/'); size = $_.Length; sha256 = (Get-FileHash -LiteralPath $_.FullName).Hash }
    })
    Write-Text (Join-Path $Directory 'update-manifest.json') ([ordered]@{ format = 1; version = $ReleaseVersion; architecture = 'x64'; toolchain = 'ucrt'; files = $files } | ConvertTo-Json -Depth 5)
}
function Run-Update([string]$Name,[string]$Archive,[string]$Checksum,[bool]$Success) {
    $env:NESTZIP_TEST_RUNTIME = $stage
    $arguments = @('-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',('"'+$helper+'"'),'-Package',('"'+$Archive+'"'),'-Sha256',$Checksum,'-Version',$version,'-TargetDirectory',('"'+$target+'"'),'-NoRestart')
    $savedPath = $env:PATH
    try {
        $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
        $process = Start-Process -FilePath $powershell -ArgumentList $arguments -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $root "$Name.stdout.log") -RedirectStandardError (Join-Path $root "$Name.stderr.log")
        if (-not $process.WaitForExit(60000)) { $process.Kill(); $process.WaitForExit(); throw "Update helper timed out: $Name" }
        $result = Get-Content -LiteralPath (Join-Path $root 'update-result.json') -Raw | ConvertFrom-Json
        Assert ($result.success -eq $Success) "Unexpected helper result ($Name): $($result.error)"
        Assert (($process.ExitCode -eq 0) -eq $Success) "Unexpected helper exit code: $Name"
        $errors = @{ 'checksum-rejection' = 'checksum mismatch'; 'traversal-rejection' = 'Unsafe update file path'; 'version-rejection' = 'manifest does not match'; 'content-hash-rejection' = 'checksum mismatch'; 'old-control-path-rejection' = 'Invalid manifest file path'; 'startup-failure-rolls-back' = 'startup failed' }
        if ($errors.ContainsKey($Name)) { Assert ($result.error -match $errors[$Name]) "Unexpected rejection reason ($Name): $($result.error)" }
        Write-Host "PASS $Name"
        return $result
    } finally { $env:PATH = $savedPath; $env:NESTZIP_TEST_RUNTIME = $null }
}
Write-Text (Join-Path $target 'NestZip.exe') 'original application'
Write-Text (Join-Path $target 'unrelated.txt') 'preserve user file'
Write-Text (Join-Path $target 'retired.txt') 'old owned file'
Write-Text (Join-Path $target 'modified.txt') 'old data'
$oldFiles = @('retired.txt','modified.txt') | ForEach-Object { @{ path = $_; sha256 = (Get-FileHash -LiteralPath (Join-Path $target $_)).Hash; size = (Get-Item -LiteralPath (Join-Path $target $_)).Length } }
Write-Text (Join-Path $target 'update-manifest.json') (@{ format = 1; version = '0.0.1'; architecture = 'x64'; files = @($oldFiles) } | ConvertTo-Json -Depth 5)
Write-Text (Join-Path $target 'modified.txt') 'user modified data'
$validManifest = Get-Content -LiteralPath (Join-Path $stage 'update-manifest.json') -Raw
$validHash = (Get-FileHash -LiteralPath $valid).Hash
$null = Run-Update 'checksum-rejection' $valid ('0'*64) $false
Assert ((Get-Content -LiteralPath (Join-Path $target 'NestZip.exe') -Raw) -eq 'original application') 'Checksum failure changed original files.'

$manifest = $validManifest | ConvertFrom-Json
$manifest.files[0].path = '../escaped.txt'
Write-Text (Join-Path $stage 'update-manifest.json') ($manifest | ConvertTo-Json -Depth 5)
$null = Run-Update 'traversal-rejection' $failureFixture (Get-FileHash -LiteralPath $failureFixture).Hash $false
Assert (-not (Test-Path -LiteralPath (Join-Path $root 'escaped.txt'))) 'Archive path escaped target.'
$manifest = $validManifest | ConvertFrom-Json; $manifest.version = '0.0.0'
Write-Text (Join-Path $stage 'update-manifest.json') ($manifest | ConvertTo-Json -Depth 5)
$null = Run-Update 'version-rejection' $failureFixture (Get-FileHash -LiteralPath $failureFixture).Hash $false
$manifest = $validManifest | ConvertFrom-Json; $manifest.files[0].sha256 = '0'*64
Write-Text (Join-Path $stage 'update-manifest.json') ($manifest | ConvertTo-Json -Depth 5)
$null = Run-Update 'content-hash-rejection' $failureFixture (Get-FileHash -LiteralPath $failureFixture).Hash $false
Write-Text (Join-Path $stage 'update-manifest.json') $validManifest

$previousManifestPath = Join-Path $target 'update-manifest.json'
$previousManifest = Get-Content -LiteralPath $previousManifestPath -Raw
$invalidPrevious = $previousManifest | ConvertFrom-Json; $invalidPrevious.files[0].path = '.7zipcontext-update.lock'
Write-Text $previousManifestPath ($invalidPrevious | ConvertTo-Json -Depth 5)
$null = Run-Update 'old-control-path-rejection' $valid $validHash $false
Write-Text $previousManifestPath $previousManifest

$success = Run-Update 'complete-runtime-update' $valid $validHash $true
Assert ((Get-FileHash -LiteralPath (Join-Path $target 'NestZip.exe')).Hash -eq $referenceHash) 'New binary differs from release.'
Assert ((Get-Content -LiteralPath (Join-Path $target 'unrelated.txt') -Raw) -eq 'preserve user file') 'Unrelated file changed.'
Assert ((Get-Content -LiteralPath (Join-Path $target 'modified.txt') -Raw) -eq 'user modified data') 'Modified old file changed.'
Assert (-not (Test-Path -LiteralPath (Join-Path $target 'retired.txt'))) 'Unmodified retired file remains.'
Assert (Test-Path -LiteralPath (Join-Path $success.backup 'retired.txt')) 'Retired file has no backup.'

$before = @{}; Get-ChildItem -LiteralPath $target -Recurse -File | Where-Object FullName -NotMatch '[\\/]\.7zipcontext-' | ForEach-Object { $before[$_.FullName] = (Get-FileHash -LiteralPath $_.FullName).Hash }
Copy-Item -LiteralPath $failureFixture -Destination (Join-Path $stage 'NestZip.exe') -Force
Write-Manifest $stage $version
$rollback = Run-Update 'startup-failure-rolls-back' $failureFixture (Get-FileHash -LiteralPath $failureFixture).Hash $false
Assert ($rollback.error -eq 'Updated application startup failed: 23') "Unexpected rollback trigger: $($rollback.error)"
foreach ($path in $before.Keys) { Assert ((Get-FileHash -LiteralPath $path).Hash -eq $before[$path]) "Rollback did not restore $path" }
Assert (@(Get-ChildItem -LiteralPath $target -Directory -Filter '.7zipcontext-update-stage-*').Count -eq 0) 'Update left a staging directory.'
Write-Host "Update helper integration tests passed. Artifacts: $root"
