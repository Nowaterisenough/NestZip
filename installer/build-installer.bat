@echo off
setlocal
pushd "%~dp0.."
pwsh -NoProfile -Command "$ErrorActionPreference = 'Stop'; $version = [Diagnostics.FileVersionInfo]::GetVersionInfo((Resolve-Path 'build/install/NestZip.exe').Path).ProductVersion; & ./scripts/ci/Build-WindowsPackages.ps1 -Version $version -InstallDir build/install -OutputDir build/installer -LocalBuild"
set "result=%errorlevel%"
popd
exit /b %result%
