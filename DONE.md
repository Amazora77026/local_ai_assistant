# DONE — Журнал фактического состояния проекта

> **Назначение:** вторая половина контекста. `ROADMAP.md` = что планируется.
> `DONE.md` = что реально сделано. Прикладывается к каждому новому чату.
> **Правило:** не удалять старые записи. Переделки — дописывать с датой.

---

## 0. Окружение

**Машина:**
- GPU: NVIDIA RTX 5080 16 ГБ (Blackwell, sm_120), драйвер 610.47
- CPU: AMD Ryzen 9 7900X (12 ядер)
- RAM: 32 ГБ DDR5-6000
- ОС: Windows 10 Pro 19045.6093

**Инструменты (проверено 19.12.2026):**

| Инструмент | Версия | Статус |
|---|---|---|
| CMake | 4.5.2 | ✅ |
| CUDA Toolkit | 13.5 (V13.5.79) | ✅ |
| MSVC (VS 2026) | 19.51.36257 | ✅ |
| Git | 2.56.0.windows.2 | ✅ |
| Tesseract | 5.4.0.20240606 (leptonica 1.84.1), языки: eng/osd/rus, в PATH | ✅ |
| nvidia-smi | 16303 MiB, драйвер 610.47 | ✅ |

**Заметки:**
- Генератор CMake: `"Visual Studio 18 2026"` (VS 2026 v18).
- CUDA UMD 13.3 < nvcc 13.5 — для своей сборки llama.cpp это нормально (собираем под 13.5).
- Whisper сборка `whisper-cublas-12.4.0` — под CUDA 12.4. При ошибке `cublas64_12.dll not found` (Месяц 4) — докинуть DLL или собрать whisper из исходников под 13.5.

---

## 1. Зависимости в `third_party/`

| Зависимость | Путь | Статус | Примечание |
|---|---|---|---|
| llama.cpp (исходники) | `third_party/llama.cpp/` | ✅ | CMakeLists.txt (11 КБ), include/llama.h (92 КБ), `--depth 1` |
| ImGui | `third_party/imgui/` | ✅ | imgui.cpp (1.0 МБ), backends/imgui_impl_win32.cpp (52 КБ), backends/imgui_impl_dx11.cpp (36 КБ) |
| nlohmann/json | `third_party/nlohmann_json/json.hpp` | ✅ | 953 436 байт |
| SQLite amalgamation | `third_party/sqlite/` | ✅ | sqlite3.c (9.8 МБ), sqlite3.h (700 КБ) |
| stb_image_write | `third_party/stb/stb_image_write.h` | ✅ | 80 947 байт |
| cpp-httplib | `third_party/httplib/httplib.h` | ✅ | 930 048 байт |
| whisper.cpp (готовая сборка) | `third_party/whisper-cublas-12.4.0-bin-x64/Release/` | ✅ | 1.9.6 |

**Удалено:** `llama-b13512-bin-win-cuda-13.5-x64/` — не нужна, есть исходники.

---

## 2. Модели в `models/`

| Модель | Файл | Статус |
|---|---|---|
| Qwen2.5-7B-Instruct Q4_K_M (часть 1) | `qwen2.5-7b-instruct-q4_k_m-00001-of-00002.gguf` | ✅ |
| Qwen2.5-7B-Instruct Q4_K_M (часть 2) | `qwen2.5-7b-instruct-q4_k_m-00002-of-00002.gguf` | ✅ |
| Whisper large-v3-turbo | `ggml-large-v3-turbo.bin` | ✅ |

**Важно:** split-GGUF — обе части обязательны, запускать только с двумя файлами в одной папке.

---

## 3. Что сделано по месяцам

### Месяц 1 — Ядро LLM + скелет агента
- [ ] CMake-скелет (корневой `CMakeLists.txt` + `cmake/Dependencies.cmake`)
- [ ] `LlmEngine` — обёртка над `llama.h`
- [ ] GBNF-грамматика для tool-call JSON
- [ ] `Tool`, `ToolRegistry`
- [ ] `AgentLoop` (история, лимиты, отмена)
- [ ] Tools: `open_app`, `type_text`, `finish`
- [ ] CLI-цикл, `config.json`, `prompt.txt`, лог в JSON-lines
- [ ] Демо: «открой блокнот и напиши привет»

### Месяц 2 — Глаза + базовые руки
- [ ] `ScreenContext` (WinAPI + Tesseract + UIA)
- [ ] Tools: `read_screen`, `read_clipboard`, `write_clipboard`, `press_key`, `click`
- [ ] Память сессии + суммаризация
- [ ] `--dry-run`, sandbox, allowlist
- [ ] Демо: «прочитай, что в блокноте, и перескажи»

### Месяц 3 — Память и планирование
- [ ] SQLite + эмбеддинги (`llama_get_embeddings`)
- [ ] RAG по локальным файлам
- [ ] Планировщик (разбиение задачи на шаги)
- [ ] Few-shot в `examples.jsonl`
- [ ] Демо: «найди в заметках X и напиши в блокнот»

### Месяц 4 — Интерфейс и голос
- [ ] ImGui (Win32 + DX11)
- [ ] whisper.cpp (STT) + TTS (Silero/SAPI5)
- [ ] Tools: `find_window`, `focus_window`, `take_screenshot`, `run_shell`, `ask_user`
- [ ] Логирование latency
- [ ] Демо: голос → действие → голос

### Месяц 5 — Фарш и полировка
- [ ] 2–3 stretch-модуля: ___ (заполнить при выборе)
- [ ] README, демо-видео, презентация
- [ ] Финальный сценарий-«вау»

---

## 4. Отклонения от ROADMAP

| Дата | Что | Почему |
|---|---|---|
| 19.12.2026 | Файл называется `ROADMAP.md`, а не `PROJECT_SPEC.md` | Так назвали при создании репо |
| 19.12.2026 | Удалена готовая сборка `llama-b13512-bin-win-cuda-13.5-x64` | Не нужна: линкуем `llama` из исходников |

---

## 5. Как проверить состояние (для нового чата)

```cmd
cd /d C:\Users\dmitr\Downloads\AIP\local_ai_assistant
dir /b
dir /b third_party
dir /b models
dir third_party\llama.cpp\CMakeLists.txt
dir third_party\llama.cpp\include\llama.h
dir third_party\imgui\imgui.cpp
dir third_party\imgui\backends\imgui_impl_win32.cpp
dir third_party\imgui\backends\imgui_impl_dx11.cpp
dir third_party\nlohmann_json\json.hpp
dir third_party\sqlite\sqlite3.c
dir third_party\stb\stb_image_write.h
dir third_party\httplib\httplib.h
cmake --version
nvcc --version
tesseract --version
tesseract --list-langs
git --version
```

---

## 6. Следующий шаг

**Сейчас:** получить CMake-скелет Месяца 1, собрать, убедиться, что `main.exe` печатает `Jarvis skeleton OK` и линкует `llama` + `sqlite3`.
**После этого:** реализовать `LlmEngine` (загрузка модели, токенизация, сэмплинг) и прогнать первый ответ от Qwen2.5-7B.