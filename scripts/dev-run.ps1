param(
  [switch]$Mock
)

$ErrorActionPreference = "Stop"
$env:VSLANG = "1033"

$root = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $root "build"
$logsDir = Join-Path $root "logs"
$adapterLog = Join-Path $logsDir "adapter_hub.log"
$adapterErr = Join-Path $logsDir "adapter_hub.err.log"

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
  throw "cmake is not installed or not in PATH. Please install CMake 3.20+."
}

if (-not (Get-Command python -ErrorAction SilentlyContinue)) {
  throw "python is not installed or not in PATH."
}

if (!(Test-Path $buildDir)) {
  New-Item -ItemType Directory -Path $buildDir | Out-Null
}
if (!(Test-Path $logsDir)) {
  New-Item -ItemType Directory -Path $logsDir | Out-Null
}

Push-Location $buildDir
cmake .. | Out-Host
cmake --build . --config Release | Out-Host
Pop-Location

# Prevent stale adapter instance from occupying 18900 and causing silent startup failure.
Get-CimInstance Win32_Process |
  Where-Object {
    $_.Name -match '^python(\.exe)?$' -and
    $_.CommandLine -match 'adapter_hub\.py'
  } |
  ForEach-Object {
    Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue
  }

# Prevent stale UI process from occupying 18901.
Get-Process -Name "island_2_0" -ErrorAction SilentlyContinue |
  ForEach-Object {
    Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue
  }

if (Test-Path $adapterLog) { Remove-Item -LiteralPath $adapterLog -Force -ErrorAction SilentlyContinue }
if (Test-Path $adapterErr) { Remove-Item -LiteralPath $adapterErr -Force -ErrorAction SilentlyContinue }

$pyArgs = @("-u", (Join-Path $root "python\adapter_hub.py"))
if ($Mock) {
  $pyArgs += "--mock"
}

$py = Start-Process `
  -FilePath "python" `
  -ArgumentList $pyArgs `
  -WorkingDirectory $root `
  -RedirectStandardOutput $adapterLog `
  -RedirectStandardError $adapterErr `
  -PassThru

$adapterReady = $false
for ($i = 0; $i -lt 20; $i++) {
  Start-Sleep -Milliseconds 200
  if ($py.HasExited) {
    break
  }
  $listen = Get-NetTCPConnection -State Listen -ErrorAction SilentlyContinue |
    Where-Object { $_.LocalAddress -eq '127.0.0.1' -and $_.LocalPort -eq 18900 -and $_.OwningProcess -eq $py.Id }
  if ($listen) {
    $adapterReady = $true
    break
  }
}

if (-not $adapterReady) {
  $stderr = ""
  if (Test-Path $adapterErr) {
    $stderr = (Get-Content -Path $adapterErr -Raw -ErrorAction SilentlyContinue)
  }
  if ($py -and -not $py.HasExited) {
    Stop-Process -Id $py.Id -Force -ErrorAction SilentlyContinue
  }
  throw "adapter_hub failed to start on 127.0.0.1:18900. See logs\adapter_hub.err.log`n$stderr"
}

try {
  $exe = Join-Path $buildDir "cpp\Release\island_2_0.exe"
  if (!(Test-Path $exe)) {
    $exe = Join-Path $buildDir "cpp\island_2_0.exe"
  }

  if (!(Test-Path $exe)) {
    throw "Built executable not found: $exe"
  }

  & $exe
} finally {
  if ($py -and !$py.HasExited) {
    Stop-Process -Id $py.Id -Force
  }
}
