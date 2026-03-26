#Requires -Version 5.1
<#
.SYNOPSIS
  一键 Release 构建并输出绿色免安装目录 + ZIP（Windows x64）。

.DESCRIPTION
  - 构建 netpulse-desktop（需已安装 Npcap 且 CMake 能找到 PcapPlusPlus）
  - 复制 exe、vcpkg 三元组 bin 下 DLL（不含 wpcap/Packet，用户须自行安装 Npcap）
  - 复制 web/dist -> gui/，生成 start.bat、README_PORTABLE.txt、空 data/
  - 生成 dist/NetPulse-win-x64.zip

.PARAMETER Triplet
  与 setup-env 一致，默认 x64-windows。

.PARAMETER OutName
  输出文件夹名前缀，默认 NetPulse-win-x64。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File scripts/package-portable.ps1
#>
param(
  [string]$Triplet = "x64-windows",
  [string]$OutName = "NetPulse-win-x64"
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
Set-Location $RepoRoot

$envLocal = Join-Path $RepoRoot "scripts\env-local.ps1"
if (Test-Path $envLocal) {
  . $envLocal
}

if ([string]::IsNullOrWhiteSpace($env:VCPKG_ROOT) -or -not (Test-Path (Join-Path $env:VCPKG_ROOT "vcpkg.exe"))) {
  Write-Error "请先运行 scripts/setup-env.ps1，或设置环境变量 VCPKG_ROOT 指向有效 vcpkg 根目录。"
}

function Test-Cmd($Name) {
  return [bool](Get-Command $Name -ErrorAction SilentlyContinue)
}

if (-not (Test-Cmd "cmake")) { Write-Error "未找到 cmake" }
if (-not (Test-Cmd "node")) { Write-Error "未找到 node（用于构建 web）" }

Write-Host "`n=== 构建前端 web/dist ===" -ForegroundColor Cyan
$webDist = Join-Path $RepoRoot "web\dist"
if (-not (Test-Path (Join-Path $webDist "index.html"))) {
  Push-Location (Join-Path $RepoRoot "web")
  try {
    if (-not (Test-Path "node_modules")) {
      if (Test-Path "package-lock.json") { npm ci } else { npm install }
    }
    npm run build
  }
  finally {
    Pop-Location
  }
}
if (-not (Test-Path (Join-Path $webDist "index.html"))) {
  Write-Error "web/dist 缺失 index.html，前端构建失败。"
}

$buildDir = Join-Path $RepoRoot "build\portable"
$toolchain = Join-Path $env:VCPKG_ROOT "scripts\buildsystems\vcpkg.cmake"

Write-Host "`n=== CMake 配置 (Release) ===" -ForegroundColor Cyan
$genArgs = @(
  "-S", $RepoRoot,
  "-B", $buildDir,
  "-DCMAKE_TOOLCHAIN_FILE=$toolchain",
  "-DVCPKG_TARGET_TRIPLET=$Triplet"
)

$useNinja = Test-Cmd "ninja"
if ($useNinja) {
  $genArgs += @("-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release")
}

& cmake @genArgs
if ($LASTEXITCODE -ne 0) { Write-Error "CMake 配置失败" }

Write-Host "`n=== 编译 ===" -ForegroundColor Cyan
if ($useNinja) {
  & cmake --build $buildDir
}
else {
  & cmake --build $buildDir --config Release
}
if ($LASTEXITCODE -ne 0) { Write-Error "编译失败" }

$exe = Get-ChildItem -Path $buildDir -Recurse -Filter "netpulse-desktop.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $exe) {
  $msg = "未找到 netpulse-desktop.exe。通常因为 CMake 未找到 PcapPlusPlus（需先安装 Npcap 并重新配置）。`n" +
    "请安装 Npcap 后删除 $buildDir 再重新运行本脚本。"
  Write-Error $msg
}

$distRoot = Join-Path $RepoRoot "dist"
$stage = Join-Path $distRoot $OutName
if (Test-Path $stage) {
  Remove-Item -Recurse -Force $stage
}
New-Item -ItemType Directory -Path $stage -Force | Out-Null

Write-Host "`n=== 组装绿色目录: $stage ===" -ForegroundColor Cyan
Copy-Item -Path $exe.FullName -Destination (Join-Path $stage "netpulse-desktop.exe") -Force

# 清单模式下运行时 DLL 在「构建目录/vcpkg_installed」或「仓库根/vcpkg_installed」，不在 vcpkg 克隆的 installed/
$vcpkgBinCandidates = @(
  (Join-Path $buildDir "vcpkg_installed\$Triplet\bin"),
  (Join-Path $RepoRoot "vcpkg_installed\$Triplet\bin"),
  (Join-Path $env:VCPKG_ROOT "installed\$Triplet\bin")
)
$copiedDlls = @{}
foreach ($vcpkgBin in $vcpkgBinCandidates) {
  if (-not (Test-Path $vcpkgBin)) {
    continue
  }
  Write-Host "复制 vcpkg DLL 自: $vcpkgBin" -ForegroundColor DarkGray
  Get-ChildItem -Path $vcpkgBin -Filter "*.dll" | ForEach-Object {
    $n = $_.Name
    if ($n -match '^(wpcap|Packet)') {
      Write-Host "跳过（Npcap 组件，勿随包分发）: $n" -ForegroundColor DarkYellow
      return
    }
    if ($copiedDlls.ContainsKey($n)) {
      return
    }
    Copy-Item $_.FullName -Destination $stage -Force
    $copiedDlls[$n] = $true
  }
}
if ($copiedDlls.Count -eq 0) {
  Write-Warning "未从任何候选路径复制到 DLL。请确认已用 vcpkg 工具链完成配置/编译，且存在: $($vcpkgBinCandidates[0])"
}

# 若 CMake 已将部分依赖放在 exe 同目录，一并带上
$exeDir = $exe.DirectoryName
if ($exeDir -and (Test-Path $exeDir)) {
  Get-ChildItem -Path $exeDir -Filter "*.dll" -ErrorAction SilentlyContinue | ForEach-Object {
    $n = $_.Name
    if ($n -match '^(wpcap|Packet)') {
      return
    }
    if ($copiedDlls.ContainsKey($n)) {
      return
    }
    Copy-Item $_.FullName -Destination $stage -Force
    $copiedDlls[$n] = $true
  }
}

$guiDest = Join-Path $stage "gui"
New-Item -ItemType Directory -Path $guiDest -Force | Out-Null
Copy-Item -Path (Join-Path $webDist "*") -Destination $guiDest -Recurse -Force

$dataDir = Join-Path $stage "data"
New-Item -ItemType Directory -Path $dataDir -Force | Out-Null

$startBat = Join-Path $stage "start.bat"
@'
@echo off
setlocal
cd /d "%~dp0"
set "PATH=%~dp0;%PATH%"
start "" "%~dp0netpulse-desktop.exe" --gui "%~dp0gui" --data "%~dp0data"
endlocal
'@ | Set-Content -Path $startBat -Encoding ASCII

$readmePortable = Join-Path $stage "README_PORTABLE.txt"
@'
NetPulse 绿色版（Windows x64）
========================

使用步骤
--------
1. 若尚未安装，请先安装 Npcap：https://npcap.com/
   安装时建议勾选 "Install Npcap in WinPcap API-compatible Mode"。
   本压缩包不得捆绑 wpcap.dll / Packet.dll（许可限制）。

2. 双击 start.bat 启动；浏览器访问 http://127.0.0.1:8081 （默认绑定本机回环）。

3. 数据与索引写入本目录下的 data\ 。

4. 若提示缺少 DLL：请重新用本仓库 scripts/package-portable.ps1 打绿色包（会从 vcpkg_installed 复制依赖 DLL）。
   若仍缺 VCRUNTIME140 等，请安装「Microsoft Visual C++ 可再发行组件」。
   若自行链接了 nDPI 动态库，请把 ndpi.dll 放到与本目录 netpulse-desktop.exe 相同路径。

可选环境变量（在 cmd 中 set 后再运行 exe）
------------------------------------------
NETPULSE_IFACE    抓包网卡名称
NETPULSE_BIND     默认 127.0.0.1
NETPULSE_HTTP     未使用；端口由命令行或默认值决定

许可
----
若包含 nDPI 相关二进制，请遵守 LGPL-3.0（动态链接与再链接义务等）。
源码仓库请参见项目 README。
'@ | Set-Content -Path $readmePortable -Encoding UTF8

$zipPath = Join-Path $distRoot "$OutName.zip"
if (Test-Path $zipPath) {
  Remove-Item -Force $zipPath
}
Write-Host "`n=== 压缩 ZIP: $zipPath ===" -ForegroundColor Cyan
Compress-Archive -Path $stage -DestinationPath $zipPath -CompressionLevel Optimal -Force

Write-Host "`n完成:" -ForegroundColor Green
Write-Host "  目录: $stage"
Write-Host "  ZIP : $zipPath"
