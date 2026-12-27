# Optional Windows 11 sparse-package integration. The MSI owns the desktop app
# and classic context-menu entries, so AppX policy cannot roll back the install.
param([string]$InstallDir = $PSScriptRoot, [int]$UiLevel = 5)
$ErrorActionPreference = 'Stop'
$env:PSModulePath = [IO.Path]::Combine($PSHOME, 'Modules')
$InstallDir = [IO.Path]::GetFullPath($InstallDir).TrimEnd('\')
$dataDirectory = Join-Path $env:LOCALAPPDATA '7ZipContext'
[IO.Directory]::CreateDirectory($dataDirectory) | Out-Null
$logFile = Join-Path $dataDirectory 'registration.log'
$stateFile = Join-Path $dataDirectory 'shell-registration.json'
$utf8 = [Text.UTF8Encoding]::new($false)
function Write-RegistrationLog([string]$Message) {
    $line = '[' + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + '] ' + $Message
    try { [IO.File]::AppendAllText($logFile,$line+[Environment]::NewLine,$utf8) } catch { }
    Write-Host $line
}
Write-RegistrationLog "Optional sparse registration: $InstallDir"
foreach ($relative in '7ZipContextApp.exe','7ZipContext.dll','AppxManifest.xml') {
    if (-not (Test-Path -LiteralPath (Join-Path $InstallDir $relative) -PathType Leaf)) { throw "Required application file is missing: $relative" }
}
$policy = Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\Appx' -ErrorAction SilentlyContinue
$settings = Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock' -ErrorAction SilentlyContinue
$developerMode = $settings.AllowDevelopmentWithoutDevLicense -eq 1
if ($null -ne $policy.AllowDevelopmentWithoutDevLicense) { $developerMode = $policy.AllowDevelopmentWithoutDevLicense -eq 1 }
$msix = Join-Path $InstallDir 'NestZipShell.msix'
$packaged = [Environment]::OSVersion.Version.Build -ge 22000 -and (Test-Path -LiteralPath $msix -PathType Leaf)
if (-not $developerMode -and -not $packaged) {
    Write-RegistrationLog 'Developer mode is disabled. Desktop application and classic context menu remain available; optional unsigned sparse registration was skipped.'
    return
}
if (@(Get-Command Add-AppxPackage,Get-AppxPackage -ErrorAction SilentlyContinue).Count -ne 2) {
    Write-RegistrationLog 'AppX deployment is unavailable. Optional sparse registration was skipped.'
    return
}
try {
    if ($packaged) {
        $family = '7ZipContext_5a4z1qh3ex02p'
        $identity = ([xml](Get-Content -LiteralPath (Join-Path $InstallDir 'AppxManifest.xml') -Raw)).Package.Identity
        $expected = '7ZipContext_' + $identity.Version + '_x64__5a4z1qh3ex02p'
        $current = Get-AppxPackage -Name '7ZipContext' | Where-Object PackageFamilyName -eq $family
        if ($current -and (Test-Path -LiteralPath $stateFile)) {
            $saved = Get-Content -LiteralPath $stateFile -Raw -Encoding UTF8 | ConvertFrom-Json
            if ($saved.installDirectory -eq $InstallDir -and $saved.packageFullName -eq $current.PackageFullName -and
                $current.PackageFullName -eq $expected -and $current.Status -eq 'Ok') {
                Write-RegistrationLog 'Windows 11 menu is already registered for this installation.'
                return
            }
        }
        $principal = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
        if ($principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
            Add-AppxPackage -Path $msix -ExternalLocation $InstallDir -AllowUnsigned -ErrorAction Stop
        } elseif ($UiLevel -ge 4) {
            # Elevate only the AppX deployment. Keep ownership and logs with the installing user.
            $deploy = "Add-AppxPackage -Path '{0}' -ExternalLocation '{1}' -AllowUnsigned -ErrorAction Stop" -f $msix.Replace("'", "''"), $InstallDir.Replace("'", "''")
            $powershell = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
            $process = Start-Process -FilePath $powershell -Verb RunAs -WindowStyle Hidden -Wait -PassThru -ArgumentList @('-NoProfile','-NonInteractive','-Command',('"' + $deploy + '"'))
            if ($process.ExitCode -ne 0) { throw 'Elevated Windows 11 menu deployment failed.' }
        } else {
            Write-RegistrationLog 'Silent installation needs an elevated token for the Windows 11 menu.'
            return
        }
        $package = Get-AppxPackage -Name '7ZipContext' -ErrorAction Stop | Where-Object PackageFullName -eq $expected
    } else {
        Add-AppxPackage -Register (Join-Path $InstallDir 'AppxManifest.xml') -ExternalLocation $InstallDir -ErrorAction Stop
        $package = Get-AppxPackage -Name '7ZipContext' -ErrorAction Stop
    }
    if (-not $package) { throw 'Sparse package was not found after registration.' }
    $state = [ordered]@{ installDirectory = $InstallDir; packageFullName = $package.PackageFullName }
    [IO.File]::WriteAllText($stateFile,($state | ConvertTo-Json),$utf8)
    Write-RegistrationLog 'Optional Windows 11 context menu registered successfully.'
} catch {
    Write-RegistrationLog ('Optional sparse registration was not completed: ' + $_.Exception.Message)
    Write-RegistrationLog 'Desktop application and classic context menu remain available.'
}
