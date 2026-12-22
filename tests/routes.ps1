# Run from the repository root with PowerShell 7 after building Release.
param([switch]$Benchmark, [ValidateSet('main','small','both')][string]$Router = 'both',
      [ValidateRange(1,100)][int]$Rounds = 5, [switch]$Cpu)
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
if ($Benchmark) {
    $modes = if ($Router -eq 'both') { 'main','small' } else { $Router }
    $batch = @($requests[0..($cases.Count-1)]) * ($Rounds + 1) + @('/exit')
    foreach ($mode in $modes) {
        $options = @('--dry-run','--route-timing','--router',$mode)
        if ($Cpu) { $options += '--cpu' }
        $log = $batch | .\build\bin\Release\ai_assistant.exe @options
        if ($LASTEXITCODE -ne 0) { throw "Router failed: $mode" }
        $log | Where-Object { $_ -like '*router*' } | Select-Object -First 1
        $rows = @($log | ForEach-Object {
            if ($_ -match '^> \[(rule|model)\] (\w+) (\d+)us$') {
                [pscustomobject]@{Source=$Matches[1]; Route=$Matches[2]; Us=[long]$Matches[3]}
            }
        })
        if ($rows.Count -ne ($Rounds+1)*$cases.Count) { throw "Unexpected sample count for $mode" }
        # The first full pass is warm-up. Leave model loading and console I/O out.
        $rows = @($rows | Select-Object -Skip $cases.Count)
        $queries = @($cases.Keys)
        $errors = @()
        $modelErrors = 0
        for ($i=0; $i -lt $rows.Count; $i++) {
            $q = $queries[$i % $cases.Count]
            if ($rows[$i].Route -ne $cases[$q]) {
                if ($rows[$i].Source -eq "model") { $modelErrors++ }
                $errors += "$q -> $($rows[$i].Route), expected $($cases[$q])"
            }
        }
        foreach ($group in 'all','model','rule') {
            $samples = @($rows | Where-Object { $group -eq 'all' -or $_.Source -eq $group } |
                Select-Object -ExpandProperty Us | Sort-Object)
            $n = $samples.Count
            if (!$n) { continue }
            if ($group -eq "model") { "model_correct=$($n-$modelErrors)/$n" }
            $median = ($samples[[math]::Floor(($n-1)/2)] + $samples[[math]::Floor($n/2)]) / 2000
            $avg = ($samples | Measure-Object -Average).Average / 1000
            $p95 = $samples[[math]::Ceiling($n*0.95)-1] / 1000
            "$group n=$n mean_ms=$([math]::Round($avg,3)) median_ms=$median p95_ms=$p95"
        }
        "correct=$($rows.Count-$errors.Count)/$($rows.Count)"
        $errors | Group-Object | ForEach-Object { "$($_.Count)x $($_.Name)" }
    }
    return
}
$options = @('--dry-run')
if ($Router -ne 'both') { $options += @('--router',$Router) }
if ($Cpu) { $options += '--cpu' }
$lines = $requests | .\build\bin\Release\ai_assistant.exe @options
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
