# Remove only the optional sparse registration owned by this application path.
$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'unregister.ps1') -InstallDir $PSScriptRoot
