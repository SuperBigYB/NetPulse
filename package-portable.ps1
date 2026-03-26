#Requires -Version 5.1
# Thin wrapper: run from repo root as .\package-portable.ps1
$ErrorActionPreference = "Stop"
& (Join-Path $PSScriptRoot "scripts\package-portable.ps1") @args
