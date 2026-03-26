#Requires -Version 5.1
# Thin wrapper: run from repo root as .\setup-env.ps1
$ErrorActionPreference = "Stop"
& (Join-Path $PSScriptRoot "scripts\setup-env.ps1") @args
