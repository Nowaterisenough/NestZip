# The desktop application does not require sparse-package registration.
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'register.ps1') -InstallDir $PSScriptRoot
