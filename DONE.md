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

**Инструменты (проверено 19–21.12.2026):**

| Инструмент | Версия | Статус |
|---|---|---|
| CMake | 4.5.2 | ✅ |
| CUDA Toolkit | 13.5 (V13.5.79) | ✅ |
| MSVC (VS 2026) | 19.51.36257 | ✅ |
| Git | 2.56.0.windows.2 | ✅ |
| Tesseract | 5.4.0.20240606 (leptonica 1.84.1), языки: eng/osd/rus, в PATH | ✅ |
| nvidia-smi | 16303 MiB, драйвер 610.47 | ✅ |
| Ninja (опционально) | установлен, но не используется | — |

**Заметки:**
- Генератор CMake: `"Visual Studio 18 2026"` (VS 2026 v18).
- CUDA UMD 13.3 < nvcc 13.5 — сборка с флагом `-forward-slash-prefix-opts` работает.
- Сборка проверена: `ai_assistant.exe` печатает `AI Assistant skeleton OK`, CUDA детектит RTX 5080 (compute capability 12.0, VRAM 16302 MiB).

---

## 1. Зависимости в `third_party/`

| Зависимость | Путь | Статус | Примечание |
|---|---|---|---|
| llama.cpp (submodule) | `third_party/llama.cpp/` | ✅ | **Форк** `Amazora77026/llama.cpp`, ветка `fix/msvc-moshi-include`. HEAD = `33b1eae` (поверх upstream `ca717f3`). Патч: `#include "llama-kv-cache.h"` в `src/models/moshi.cpp` |
| ImGui | `third_party/imgui/` | ✅ | imgui.cpp, backends/imgui_impl_win32.cpp, backends/imgui_impl_dx11.cpp |
| nlohmann/json | `third_party/nlohmann_json/nlohmann/json.hpp` | ✅ | **Переложен** из `json.hpp` в подпапку `nlohmann/` — стандартный путь для `#include <nlohmann/json.hpp>` |
| SQLite amalgamation | `third_party/sqlite/` | ✅ | sqlite3.c, sqlite3.h, shell.c, sqlite3ext.h |
| stb_image_write | `third_party/stb/stb_image_write.h` | ✅ | 80 947 байт |
| cpp-httplib | `third_party/httplib/httplib.h` | ✅ | 930 048 байт |
| whisper.cpp (готовая сборка) | `third_party/whisper-cublas-12.4.0-bin-x64/Release/` | ✅ | 1.9.6 |

**Удалено:** `llama-b13512-bin-win-cuda-13.5-x64/` — не нужна, линкуем `llama` из исходников.

**Submodule настройка (`.gitmodules`):**
```ini
[submodule "third_party/llama.cpp"]
	path = third_party/llama.cpp
	url = https://github.com/Amazora77026/llama.cpp.git
	branch = fix/msvc-moshi-include
```
При клонировании: `git clone --recurse-submodules <url>` — подтянет форк с патчем.

---

## 2. Модели в `models/`

| Модель | Файл | Статус |
|---|---|---|
| Qwen2.5-7B-Instruct Q4_K_M (часть 1) | `qwen2.5-7b-instruct-q4_k_m-00001-of-00002.gguf` | ✅ |
| Qwen2.5-7B-Instruct Q4_K_M (часть 2) | `qwen2.5-7b-instruct-q4_k_m-00002-of-00002.gguf` | ✅ |
| Whisper large-v3-turbo | `ggml-large-v3-turbo.bin` | ✅ |

**Важно:** split-GGUF — в `config/config.json` `model_path` должен указывать на **первый** файл (`...-00001-of-00002.gguf`), второй подхватится автоматически.

---

## 3. Что сделано по месяцам

### Месяц 1 — Ядро LLM + скелет агента

**Скелет и сборка (закрыто):**
- [x] CMake-скелет (`CMakeLists.txt`, `cmake/Dependencies.cmake`)
- [x] `build.cmd` — скрипт сборки с флагами-обходниками
- [x] Первая сборка с CUDA — ✅
- [x] `ai_assistant.exe` печатает `AI Assistant skeleton OK`
- [x] CUDA детектит RTX 5080

**Код (заглушки готовы, реальная логика — впереди):**
- [x] `Tool.h` — интерфейс инструмента (абстрактный класс)
- [x] `ToolRegistry.h` / `.cpp` — реестр инструментов
- [x] `LlmEngine.h` / `.cpp` — **заглушка** (только `llama_backend_init`, без загрузки модели)
- [x] `AgentLoop.h` / `.cpp` — **заглушка** (`run()` возвращает строку `[stub]`)
- [x] `main.cpp` — skeleton check (7 шагов: баннер, sqlite3, LlmEngine, ToolRegistry, AgentLoop, config.json, OK)
- [x] `config/config.json`, `config/prompt.txt` — созданы

**Не сделано (следующие шаги):**
- [ ] `LlmEngine::chat()` — **реальная** загрузка Qwen2.5-7B + генерация через `llama_decode`
- [ ] GBNF-грамматика для tool-call JSON
- [ ] Tools: `open_app`, `type_text`, `finish`
- [ ] `AgentLoop::run()` — реальный агентный цикл
- [ ] Демо: «открой блокнот и напиши привет»

### Месяц 2 — Глаза + базовые руки
*(без изменений, см. ROADMAP.md)*

### Месяц 3 — Память и планирование
*(без изменений)*

### Месяц 4 — Интерфейс и голос
*(без изменений)*

### Месяц 5 — Фарш и полировка
*(без изменений)*

---

## 4. Отклонения от ROADMAP

| Дата | Что | Почему |
|---|---|---|
| 19.12.2026 | Файл называется `ROADMAP.md`, а не `PROJECT_SPEC.md` | Так назвали при создании репо |
| 19.12.2026 | Удалена готовая сборка `llama-b13512-bin-win-cuda-13.5-x64` | Не нужна: линкуем `llama` из исходников |
| 21.12.2026 | `third_party/llama.cpp` → **форк** `Amazora77026/llama.cpp`, ветка `fix/msvc-moshi-include` | В upstream-коммите `ca717f3` файл `moshi.cpp` не собирается с MSVC (missing `llama-kv-cache.h`). Форк содержит патч |
| 21.12.2026 | `nlohmann/json.hpp` переложен в `third_party/nlohmann_json/nlohmann/json.hpp` | Стандартный путь для `#include <nlohmann/json.hpp>`; без этого не компилируется `Tool.h` |
| 21.12.2026 | Сборка требует флагов `-forward-slash-prefix-opts` (CUDA) и `/Zc:char8_t-` (MSVC) | Особенности связки CMake 4.5 + CUDA 13.5 + MSVC 19.51. Зафиксировано в `build.cmd` |
| 21.12.2026 | `build.cmd` вместо ручных команд | Один скрипт: конфигурация + сборка + поиск exe. Режимы: `clean`, `reconf`, `run` |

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
dir third_party\nlohmann_json\nlohmann\json.hpp
dir third_party\sqlite\sqlite3.c
dir third_party\stb\stb_image_write.h
dir third_party\httplib\httplib.h
cmake --version
nvcc --version
tesseract --version
tesseract --list-langs
git submodule status
```

**Ожидание:**
- `third_party/llama.cpp` — submodule, хеш `33b1eae` (не `075e6c75` из upstream)
- `third_party/nlohmann_json/nlohmann/json.hpp` — существует
- `models/` — оба куска Qwen + whisper

### Сборка и запуск

```cmd
:: Из "x64 Native Tools Command Prompt for VS 2026"
cd /d C:\Users\dmitr\Downloads\AIP\local_ai_assistant
build.cmd          :: обычная пересборка
build.cmd clean    :: удалить build/ + собрать заново
build.cmd run      :: собрать + запустить ai_assistant.exe
```

**Ожидаемый вывод `ai_assistant.exe`:**
```
========================================
  AI Assistant - skeleton check
========================================
[check] sqlite3: 3.55.0
ggml_cuda_init: found 1 CUDA devices (Total VRAM: 16302 MiB):
[check] LlmEngine: backend initialized (model=models/qwen2.5-7b-instruct-q4_k_m-00001-of-00002.gguf)
[check] ToolRegistry: 0 tools
[check] AgentLoop: constructed, stop requested
[check] config.json: model=models/qwen2.5-7b-instruct-q4_k_m-00001-of-00002.gguf

AI Assistant skeleton OK
```

---

## 6. Следующий шаг

**Сейчас (задание №14):** полный рерайт `LlmEngine.cpp` — реальная загрузка `Qwen2.5-7B` через `llama_model_load_from_file` + `llama_init_from_model`, реализация `chat()` через `llama_tokenize` → `llama_decode` → сэмплер (`llama_sampler_chain`) → `llama_token_to_piece`. Плюс временный тест в `main.cpp`: спросить «Say hello in 3 words» и напечатать ответ.

**После этого:** GBNF-грамматика для tool-call JSON, первые инструменты (`open_app`, `type_text`, `finish`), реализация `AgentLoop::run()`, демо «открой блокнот и напиши привет». Это закроет Месяц 1.

---

## 7. Известные проблемы и обходные пути

**Проблема:** сборка `llama.cpp` с CUDA 13.5 + CMake 4.5 + MSVC 19.51 падает с `nvcc fatal: A single input file is required...`
**Обход:** флаг `-DCMAKE_CUDA_FLAGS="-forward-slash-prefix-opts"` в `build.cmd`. NVCC начинает воспринимать MSVC-опции (`/utf-8` и т.п.) как флаги, а не как входные файлы.

**Проблема:** `llama.cpp` не собирается из-за `char8_t` в C++20 (`error C2664`, `error C2280` в `llama-chat.cpp`)
**Обход:** флаг `-DCMAKE_CXX_FLAGS="/Zc:char8_t-"` в `build.cmd`.

**Проблема:** `moshi.cpp` (в `llama.cpp`) не находит `llama_kv_cache`
**Обход:** форк `Amazora77026/llama.cpp`, ветка `fix/msvc-moshi-include` — добавлен `#include "llama-kv-cache.h"` в `src/models/moshi.cpp` после `#include "models.h"`. Submodule указывает на этот форк.

**Проблема:** `#include <nlohmann/json.hpp>` не находит файл
**Обход:** `json.hpp` переложен в `third_party/nlohmann_json/nlohmann/json.hpp`.

**Проблема:** post-commit hook (`.git/hooks/post-commit`) не срабатывает
**Обход:** запускать `update-structure.cmd` вручную перед новым чатом. Hook не чинили — CRLF в файле мешает `sh.exe`.

---

## 8. Структура проекта (актуальная)

```
local_ai_assistant/
├── .gitignore, .gitattributes, .gitmodules
├── CMakeLists.txt               # корневой
├── ROADMAP.md, DONE.md
├── build.cmd                     # скрипт сборки
├── update-structure.cmd          # генератор STRUCTURE.txt
├── cmake/
│   └── Dependencies.cmake        # llama, sqlite3, nlohmann_json, stb
├── config/
│   ├── config.json
│   └── prompt.txt
├── src/
│   ├── main.cpp                  # skeleton check
│   ├── llm/
│   │   ├── LlmEngine.h
│   │   └── LlmEngine.cpp         # ЗАГЛУШКА → рерайт в №14
│   └── agent/
│       ├── Tool.h                # абстрактный класс
│       ├── ToolRegistry.h/.cpp   # реестр
│       └── AgentLoop.h/.cpp      # ЗАГЛУШКА → реальный цикл позже
├── third_party/
│   ├── llama.cpp/                # submodule → форк с патчем
│   ├── imgui/
│   ├── nlohmann_json/nlohmann/json.hpp
│   ├── sqlite/
│   ├── stb/
│   ├── httplib/
│   └── whisper-cublas-12.4.0-bin-x64/Release/
├── models/                       # в .gitignore
│   ├── qwen2.5-7b-instruct-q4_k_m-00001-of-00002.gguf
│   ├── qwen2.5-7b-instruct-q4_k_m-00002-of-00002.gguf
│   └── ggml-large-v3-turbo.bin
└── build/                        # в .gitignore, артефакты сборки
    └── bin/Release/ai_assistant.exe
```

---

## 9. Git-состояние (на 21.12.2026)

**Ветка:** `main`, синхронизирована с `origin/main`.
**Последний коммит:** «Month 1: skeleton compiles with CUDA; llama.cpp fork with moshi fix».
**Submodule:** `third_party/llama.cpp` → `33b1eae` (ветка `fix/msvc-moshi-include`).

**При клонировании на другой машине:**
```cmd
git clone --recurse-submodules <url>
```
или, если клонировали без флага:
```cmd
git submodule update --init --recursive
```
**Важно:** без `--recurse-submodules` папка `third_party/llama.cpp` будет пустой, сборка упадёт на `add_subdirectory`.

---

## 10. Что прикладывать в новый чат

1. `ROADMAP.md` — план
2. `DONE.md` (этот файл) — факт
3. `STRUCTURE.txt` — генерируется `update-structure.cmd`

**Стартовый запрос:**
> Прочитай ROADMAP.md, DONE.md и STRUCTURE.txt — это контекст проекта. Продолжаем с раздела 6 DONE.md: [что делаем].