#Requires -Version 5.1
<#
.SYNOPSIS
  一键准备 NetPulse 桌面端开发/打包环境（Windows）。

.DESCRIPTION
  - 检测或通过 winget 安装 CMake、Git、Ninja、Node.js LTS
  - 克隆/引导 vcpkg，并按仓库 vcpkg.json 执行 manifest 安装
  - 在 web/ 执行 npm install
  - 检测 Npcap（无法静默许可，仅提示安装方式）
  - 生成 scripts/env-local.ps1 写入 VCPKG_ROOT，供 package-portable.ps1 使用

.PARAMETER VcpkgRoot
  vcpkg 根目录；默认 <仓库根>\vcpkg（不存在则克隆）。

.PARAMETER Triplet
  vcpkg 三元组，默认 x64-windows。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File scripts/setup-env.ps1
#>
param(
  [string]$VcpkgRoot = "",
  [string]$Triplet = "x64-windows",
  [switch]$SkipVcpkgInstall,
  [switch]$SkipNpm
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
Set-Location $RepoRoot

function Test-Cmd($Name) {
  return [bool](Get-Command $Name -ErrorAction SilentlyContinue)
}

function Write-Step($Msg) {
  Write-Host "`n=== $Msg ===" -ForegroundColor Cyan
}

function Invoke-WingetIfAvailable {
  param([Parameter(Mandatory)][string]$Id, [string]$NameForUser = $Id)
  if (-not (Test-Cmd "winget")) {
    Write-Host "未检测到 winget，请手动安装: $NameForUser (winget id: $Id)"
    return $false
  }
  Write-Host "winget install $Id ..."
  winget install --id $Id -e --accept-package-agreements --accept-source-agreements 2>&1 | Out-Host
  return $true
}

Write-Step "NetPulse 环境安装 (Windows)"
Write-Host "仓库根目录: $RepoRoot"

if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
  Write-Host "提示: 当前非管理员会话；部分 winget 安装或 Npcap 可能需要提升权限。" -ForegroundColor Yellow
}

Write-Step "检查 CMake / Git / Ninja / Node"
$need = @()
if (-not (Test-Cmd "cmake")) {
  $need += "CMake"
  Invoke-WingetIfAvailable -Id "Kitware.CMake" | Out-Null
}
if (-not (Test-Cmd "git")) {
  $need += "Git"
  Invoke-WingetIfAvailable -Id "Git.Git" | Out-Null
}
if (-not (Test-Cmd "ninja")) {
  $need += "Ninja"
  Invoke-WingetIfAvailable -Id "Ninja-build.Ninja" | Out-Null
}
if (-not (Test-Cmd "node")) {
  $need += "Node"
  Invoke-WingetIfAvailable -Id "OpenJS.NodeJS.LTS" | Out-Null
}

# 重新加载 PATH（winget 安装后当前会话可能找不到）
$machinePath = [Environment]::GetEnvironmentVariable("Path", "Machine")
$userPath = [Environment]::GetEnvironmentVariable("Path", "User")
$env:Path = "$machinePath;$userPath"

foreach ($tool in @("cmake", "git", "ninja", "node")) {
  if (-not (Test-Cmd $tool)) {
    Write-Error "仍找不到 $tool ，请关闭终端后重试，或手动安装并加入 PATH。"
  }
}

$nodeMajor = 0
if (Test-Cmd "node") {
  $ver = (& node -v) -replace "^v", ""
  $nodeMajor = [int]($ver.Split(".")[0])
  if ($nodeMajor -lt 18) {
    Write-Warning "建议使用 Node.js 18+，当前: $(node -v)"
  }
}

Write-Step "vcpkg"
if ([string]::IsNullOrWhiteSpace($VcpkgRoot)) {
  $VcpkgRoot = Join-Path $RepoRoot "vcpkg"
}
$VcpkgRoot = (New-Object -TypeName System.IO.DirectoryInfo -ArgumentList $VcpkgRoot).FullName.TrimEnd('\')

Write-Host ""
Write-Host "【说明】vcpkg 默认在仓库内: $VcpkgRoot（已加入 .gitignore，勿提交）。" -ForegroundColor Yellow
Write-Host "       若需其它路径: -VcpkgRoot `"D:\tools\vcpkg`"" -ForegroundColor DarkYellow
Write-Host ""

if (-not (Test-Path (Join-Path $VcpkgRoot "vcpkg.exe"))) {
  Write-Host "克隆 vcpkg 到: $VcpkgRoot"
  $parent = Split-Path $VcpkgRoot -Parent
  if (-not (Test-Path $parent)) { New-Item -ItemType Directory -Path $parent -Force | Out-Null }
  if (-not (Test-Path $VcpkgRoot)) {
    & git clone https://github.com/microsoft/vcpkg.git $VcpkgRoot
  }
  $boot = Join-Path $VcpkgRoot "bootstrap-vcpkg.bat"
  if (-not (Test-Path $boot)) { Write-Error "bootstrap-vcpkg.bat 不存在: $VcpkgRoot" }
  Write-Host "运行 bootstrap-vcpkg.bat ..."
  & cmd /c "`"$boot`""
}

if (-not (Test-Path (Join-Path $VcpkgRoot "vcpkg.exe"))) {
  Write-Error "vcpkg.exe 未生成: $VcpkgRoot"
}

[Environment]::SetEnvironmentVariable("VCPKG_ROOT", $VcpkgRoot, "User")
$env:VCPKG_ROOT = $VcpkgRoot
Write-Host "已设置用户环境变量 VCPKG_ROOT=$VcpkgRoot"

$envLocal = Join-Path $RepoRoot "scripts\env-local.ps1"
@(
  "# 由 setup-env.ps1 生成，可 dot-source: . .\scripts\env-local.ps1",
  "`$env:VCPKG_ROOT = '$($VcpkgRoot.Replace("'", "''"))'",
  "`$env:VCPKG_DEFAULT_TRIPLET = '$Triplet'"
) | Set-Content -Path $envLocal -Encoding UTF8
Write-Host "已写入: $envLocal"

if (-not $SkipVcpkgInstall) {
  Write-Step "vcpkg manifest install ($Triplet)"
  Push-Location $RepoRoot
  try {
    & "$VcpkgRoot\vcpkg.exe" install --triplet $Triplet
  }
  finally {
    Pop-Location
  }
}
else {
  Write-Host "已跳过 vcpkg install（-SkipVcpkgInstall）"
}

if (-not $SkipNpm) {
  Write-Step "npm install (web)"
  Push-Location (Join-Path $RepoRoot "web")
  try {
    if (Test-Path "package-lock.json") {
      npm ci
    }
    else {
      npm install
    }
  }
  finally {
    Pop-Location
  }
}
else {
  Write-Host "已跳过 npm（-SkipNpm）"
}

Write-Step "Npcap 检测"
$npcapOk = $false
$windir = $env:WINDIR
if ($windir) {
  $wpcap = Join-Path $windir "System32\wpcap.dll"
  $wpcap32 = Join-Path $windir "SysWOW64\wpcap.dll"
  if ((Test-Path $wpcap) -or (Test-Path $wpcap32)) {
    $npcapOk = $true
  }
}
if (-not $npcapOk) {
  $npcapSvc = Get-Service -Name "npcap" -ErrorAction SilentlyContinue
  if ($null -ne $npcapSvc) { $npcapOk = $true }
}
if ($npcapOk) {
  Write-Host "已检测到 Npcap / WinPcap API 相关组件。" -ForegroundColor Green
}
else {
  Write-Host "未检测到 Npcap。请安装: https://npcap.com/  （建议勾选 WinPcap API-compatible mode）。" -ForegroundColor Yellow
  Write-Host "Npcap 受许可限制，本脚本无法替你静默确认安装。"
}

Write-Step "完成"
$toolchainFile = Join-Path $VcpkgRoot "scripts\buildsystems\vcpkg.cmake"
Write-Host "下一步 CMake: -DCMAKE_TOOLCHAIN_FILE=<path> -DVCPKG_TARGET_TRIPLET=$Triplet"
Write-Host "其中 <path> 为: $toolchainFile"
Write-Host "一键绿色包: powershell -ExecutionPolicy Bypass -File scripts/package-portable.ps1"
