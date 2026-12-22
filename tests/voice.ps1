# PowerShell 7, run from the project root. No microphone or speaker activity.
param([switch]$Gui)
$ErrorActionPreference = 'Stop'
$OutputEncoding = [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$voice = New-Object -ComObject SAPI.SpVoice
$ru = $voice.GetVoices('Language=419') | Select-Object -First 1
if (!$ru) { throw 'Russian SAPI voice required for this test' }
$voice.Voice = $ru
$wav = Join-Path (Get-Location) ("build/voice-{0}.wav" -f [guid]::NewGuid())
try {
    $stream = New-Object -ComObject SAPI.SpFileStream
    $stream.Format.Type = 18 # 16 kHz, 16-bit mono
    $stream.Open($wav, 3, $false)
    try {
        $voice.AudioOutputStream = $stream
        [void]$voice.Speak('Сколько свободной оперативной памяти?')
    } finally { $stream.Close() }

    if ($Gui) {
        & "$PSScriptRoot/desktop.ps1" -WavFile $wav
        return
    }
    $output = @("/voice $wav", '/exit') | .\build\bin\Release\ai_assistant.exe --dry-run
    if ($LASTEXITCODE -ne 0 -or !($output -match 'Распознано: Сколько свободной оперативной памяти') -or
        !($output -match '\[dry-run\] get_ram')) {
        throw ($output -join [Environment]::NewLine)
    }
    'PASS Russian WAV -> Whisper -> IntentRouter -> get_ram'
} finally {
    if (Test-Path -LiteralPath $wav) { Remove-Item -LiteralPath $wav }
}
