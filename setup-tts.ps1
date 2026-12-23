$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    if (!(Test-Path build/tts-env/Scripts/python.exe)) {
        py -3.12 -m venv build/tts-env
        if ($LASTEXITCODE) {throw 'Python 3.12 required'}
    }
    .\build\tts-env\Scripts\python.exe -m pip install --index-url https://download.pytorch.org/whl/cpu torch==2.8.0+cpu numpy==2.5.5
    if ($LASTEXITCODE) {throw 'PyTorch installation failed'}
    New-Item -ItemType Directory -Force models | Out-Null
    $hash = '896AB96347D5BD781AB97959D4FD6885620E5AAB52405D3445626EB7C1414B00'
    if (!(Test-Path models/v4_ru.pt)) {
        curl.exe --http1.1 -fLsS --retry 2 https://models.silero.ai/models/tts/ru/v4_ru.pt -o build/v4_ru.pt
        if ($LASTEXITCODE -or (Get-FileHash build/v4_ru.pt).Hash -ne $hash) {throw 'Unexpected Silero download'}
        Move-Item build/v4_ru.pt models/v4_ru.pt
    }
    if ((Get-FileHash models/v4_ru.pt).Hash -ne $hash) {throw 'Unexpected model checksum'}
    .\build\tts-env\Scripts\python.exe -I src/voice/silero.py build/silero-test.wav
    if ($LASTEXITCODE) {throw 'Silero synthesis failed'}
} finally { Pop-Location }
