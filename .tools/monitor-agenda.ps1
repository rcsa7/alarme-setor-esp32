param(
    [string]$DeviceUrl = "http://192.168.68.120",
    [int]$IntervalSeconds = 30,
    [int]$TimeoutSeconds = 8,
    [switch]$Once
)

$ErrorActionPreference = "Stop"
$logPath = Join-Path $PSScriptRoot "monitor-agenda.log"
$lastState = $null

function Write-MonitorEvent {
    param([string]$State, [string]$Detail)

    $timestamp = Get-Date -Format "yyyy-MM-dd HH:mm:ss"
    $line = "$timestamp [$State] $Detail"
    Write-Host $line
    Add-Content -Path $logPath -Value $line -Encoding UTF8
}

function Send-MonitorAlert {
    param([string]$Message)

    try { [console]::Beep(1200, 500) } catch {}
    $msgCommand = Get-Command msg.exe -ErrorAction SilentlyContinue
    if ($msgCommand) {
        & $msgCommand.Source $env:USERNAME "Alarme ESP32: $Message" 2>$null
    }
}

Write-MonitorEvent "START" "Monitorando $DeviceUrl/api/health a cada $IntervalSeconds segundos"

while ($true) {
    $state = "OFFLINE"
    $detail = "ESP32 sem resposta"

    try {
        $health = Invoke-RestMethod -Uri "$DeviceUrl/api/health" -TimeoutSec $TimeoutSeconds
        if ($health.ok -and $health.state_matching) {
            $state = "OK"
            $detail = "fonte=$($health.schedule_source) esperado=$($health.schedule_expected_armed) interno=$($health.internal_armed)"
        } else {
            $state = "DIVERGENCIA"
            $detail = "fonte=$($health.schedule_source) esperado=$($health.schedule_expected_armed) interno=$($health.internal_armed) central=$($health.central_feedback_armed)"
        }
    } catch {
        if ($_.Exception.Response -and [int]$_.Exception.Response.StatusCode -eq 503) {
            $state = "DIVERGENCIA"
            $detail = "ESP32 online, mas a agenda ou o relogio requer atencao"
        } else {
            $detail = $_.Exception.Message
        }
    }

    if ($state -ne $lastState) {
        Write-MonitorEvent $state $detail
        if ($state -ne "OK") {
            Send-MonitorAlert "$state - $detail"
        } elseif ($null -ne $lastState) {
            Send-MonitorAlert "comunicacao e agenda normalizadas"
        }
        $lastState = $state
    }

    if ($Once) { break }

    Start-Sleep -Seconds $IntervalSeconds
}