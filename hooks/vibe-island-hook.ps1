param(
  [Parameter(Position=0)]
  [string]$EventName = "Unknown"
)

$port = if ($env:VIBE_ISLAND_PORT) { $env:VIBE_ISLAND_PORT } else { "18900" }
$base = "http://127.0.0.1:$port"
$endpoint = if ($EventName -eq "PreToolUse") { "$base/hooks/permission" } else { "$base/hooks/event" }

$stdin = "{}"
try {
  if ([Console]::In.Peek() -ne -1) {
    $stdin = [Console]::In.ReadToEnd()
  }
} catch {}

if ([string]::IsNullOrWhiteSpace($stdin)) {
  $stdin = "{}"
}

try {
  $payload = $stdin | ConvertFrom-Json -ErrorAction Stop
} catch {
  $payload = @{}
}

if (-not $payload.hook_event_name) { $payload.hook_event_name = $EventName }
if (-not $payload.session_id) {
  if ($env:CODEX_SESSION_ID) { $payload.session_id = $env:CODEX_SESSION_ID }
  elseif ($env:CLAUDE_SESSION_ID) { $payload.session_id = $env:CLAUDE_SESSION_ID }
  else { $payload.session_id = [guid]::NewGuid().ToString() }
}
if (-not $payload.agent_type) {
  if ($env:CODEX_SESSION_ID) { $payload.agent_type = "codex" }
  elseif ($env:CLAUDE_SESSION_ID) { $payload.agent_type = "claude-code" }
  else { $payload.agent_type = "unknown" }
}

$json = $payload | ConvertTo-Json -Depth 10 -Compress

try {
  $res = Invoke-RestMethod -Uri $endpoint -Method Post -Body $json -ContentType "application/json" -TimeoutSec 30
  if ($EventName -eq "PreToolUse" -and $res.decision -eq "deny") {
    Write-Output (@{ error = "Denied by Island 2.0" } | ConvertTo-Json -Compress)
    exit 2
  }
  exit 0
} catch {
  exit 0
}
