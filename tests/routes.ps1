# Run from the repository root with PowerShell 7 after building Release.
$ErrorActionPreference = 'Stop'
$OutputEncoding = [Text.UTF8Encoding]::new($false)
$cases = [ordered]@{
    'привет' = 'CHAT'
    'как дела' = 'CHAT'
    'открой дискорд' = 'open_app'
    'не открывай Paint' = 'CANCEL'
    'как открыть блокнот?' = 'CHAT'
    'пожалуйста, запусти телеграм' = 'open_app'
    'который час?' = 'get_time'
    'сколько сейчас времени?' = 'get_time'
    'можешь открыть блокнот?' = 'open_app'
    'запусти сам' = 'open_app'
    'напиши в блокнот "тест"' = 'type_text'
    'напиши в калькулятор 321' = 'type_text'
    'напиши стих о лете' = 'CHAT'
    'что ты умеешь?' = 'CHAT'
    'не мог бы ты открыть калькулятор?' = 'open_app'
    'объясни как запустить телеграм' = 'CHAT'
    'напомни который час' = 'get_time'
    'покажи текущее время' = 'get_time'
    'сколько будет 2+2' = 'CHAT'
    'расскажи анекдот' = 'CHAT'
}
$requests = @($cases.Keys | ForEach-Object { "/route $_" }) + @('/exit')
$lines = $requests | .\build\bin\Release\ai_assistant.exe --dry-run
if ($LASTEXITCODE -ne 0) { throw "Assistant exited with $LASTEXITCODE" }
$routes = @($lines | ForEach-Object {
    if ($_ -match '^> \[(rule|model)\] (\w+)$') { $Matches[2] }
})
if ($routes.Count -ne $cases.Count) { throw 'Unexpected route count' }
$i = 0
foreach ($query in $cases.Keys) {
    if ($routes[$i] -ne $cases[$query]) { throw "$query -> $($routes[$i]), expected $($cases[$query])" }
    $i++
}
Write-Output "PASS $i routes"
