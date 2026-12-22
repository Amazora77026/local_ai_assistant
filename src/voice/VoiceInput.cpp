#include "voice/VoiceInput.h"
#include <windows.h>
#include <mmsystem.h>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <cstdint>

namespace {
namespace fs = std::filesystem;
struct Handle {
    HANDLE value;
    explicit Handle(HANDLE h) : value(h) {
        if (!h || h == INVALID_HANDLE_VALUE)
            throw std::runtime_error("Ошибка Windows: " + std::to_string(GetLastError()));
    }
    Handle(const Handle&) = delete;
    ~Handle() { CloseHandle(value); }
};

SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};

Handle temporary() {
    wchar_t dir[MAX_PATH], name[MAX_PATH];
    auto size = GetTempPathW(MAX_PATH, dir);
    if (!size || size >= MAX_PATH || !GetTempFileNameW(dir, L"stt", 0, name))
        throw std::runtime_error("Не удалось создать временный файл.");
    return Handle(CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, &inheritable, TRUNCATE_EXISTING,
                             FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr));
}

void rewindFile(HANDLE file) {
    if (!SetFilePointerEx(file, {}, nullptr, FILE_BEGIN)) throw std::runtime_error("Ошибка чтения аудио.");
}

void writeBytes(HANDLE file, const void* data, DWORD size) {
    DWORD written{};
    if (!WriteFile(file, data, size, &written, nullptr) || written != size)
        throw std::runtime_error("Не удалось сохранить аудио.");
}

struct Recording {
    HWAVEIN device{};
    WAVEHDR buffer{};
    ~Recording() {
        if (!device) return;
        waveInReset(device);
        if (buffer.dwFlags & WHDR_PREPARED) waveInUnprepareHeader(device, &buffer, sizeof(buffer));
        waveInClose(device);
    }
};

void record(HANDLE file, int seconds, HANDLE stop, const std::function<void(bool)>& status) {
    if (seconds < 1 || seconds > 30) throw std::runtime_error("voice_seconds должен быть от 1 до 30.");
    constexpr DWORD rate = 16000;
    WAVEFORMATEX format{WAVE_FORMAT_PCM, 1, rate, rate*2, 2, 16, 0};
    std::vector<int16_t> pcm(rate * seconds);
    Handle ready(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    Recording mic;
    if (waveInOpen(&mic.device, WAVE_MAPPER, &format, reinterpret_cast<DWORD_PTR>(ready.value),
                   0, CALLBACK_EVENT) != MMSYSERR_NOERROR)
        throw std::runtime_error("Микрофон недоступен. Проверьте устройство ввода и разрешения Windows.");
    auto& buffer = mic.buffer;
    buffer.lpData = reinterpret_cast<char*>(pcm.data());
    buffer.dwBufferLength = static_cast<DWORD>(pcm.size()*2);
    if (waveInPrepareHeader(mic.device, &buffer, sizeof(buffer)) ||
        waveInAddBuffer(mic.device, &buffer, sizeof(buffer)))
        throw std::runtime_error("Ошибка подготовки записи.");
    ResetEvent(ready.value);
    if (waveInStart(mic.device)) throw std::runtime_error("Не удалось начать запись.");
    if (status) status(true);
    else std::cout << "Говорите (" << seconds << " с)..." << std::endl;
    HANDLE events[] = {ready.value, stop};
    auto signal = WaitForMultipleObjects(stop ? 2 : 1, events, FALSE, (seconds+2)*1000);
    if (waveInStop(mic.device) || waveInReset(mic.device) ||
        signal > WAIT_OBJECT_0 + 1 || !(buffer.dwFlags & WHDR_DONE))
        throw std::runtime_error("Запись не завершена.");
    if (status) status(false);
    if (buffer.dwBytesRecorded < rate / 2) throw std::runtime_error("Слишком короткая запись.");
    pcm.resize(buffer.dwBytesRecorded / 2);
    size_t loud = 0;
    for (int sample : pcm) if (sample > 180 || sample < -180) ++loud;
    if (loud < 160) throw std::runtime_error("Слишком тихо. Повторите команду.");
    // Little-endian RIFF/WAVE PCM, 16 kHz, mono.
    DWORD header[] = {0x46464952, 36 + buffer.dwBytesRecorded, 0x45564157, 0x20746d66,
                      16, 0x00010001, rate, rate*2, 0x00100002, 0x61746164, buffer.dwBytesRecorded};
    writeBytes(file, header, sizeof(header));
    writeBytes(file, pcm.data(), buffer.dwBytesRecorded);
    rewindFile(file);
}

fs::path utf8Path(const std::string& value) {
    return fs::path(std::u8string(value.begin(), value.end()));
}

struct AudioFile {
    fs::path path;
    bool captured = false;

    void prepare(const std::string& filename, int seconds, HANDLE stop, const std::function<void(bool)>& status) {
        if (!filename.empty()) {
            path = fs::absolute(utf8Path(filename));
            if (!fs::is_regular_file(path) || _wcsicmp(path.extension().c_str(), L".wav") ||
                fs::file_size(path) > 32*1024*1024)
                throw std::runtime_error("Ожидается WAV до 32 МБ.");
            return;
        }
        wchar_t name[MAX_PATH]{};
        if (!GetTempFileNameW(fs::temp_directory_path().c_str(), L"stt", 0, name))
            throw std::runtime_error("Не удалось создать файл записи.");
        path = name;
        captured = true;
        auto wav = path;
        wav += L".wav";
        fs::rename(path, wav);
        path = wav;
        Handle file(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING,
                                FILE_ATTRIBUTE_TEMPORARY, nullptr));
        record(file.value, seconds, stop, status);
    }
    ~AudioFile() {
        if (captured) {
            std::error_code ec;
            fs::remove(path, ec);
            if (ec) std::cerr << "Не удалось удалить временный WAV.\n";
        }
    }
};
}

std::string VoiceInput::transcribe(const std::string& filename, HANDLE stop, std::function<void(bool)> status) const {
    auto exe = fs::absolute(utf8Path(executable));
    auto weights = fs::absolute(utf8Path(model));
    if (!fs::is_regular_file(exe) || !fs::is_regular_file(weights))
        throw std::runtime_error("Проверьте whisper_cli и whisper_model в config.json.");
    AudioFile audio;
    audio.prepare(filename, stop ? 30 : seconds, stop, status);
    Handle empty(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable, OPEN_EXISTING, 0, nullptr));
    auto output = temporary();
    auto errors = temporary();
    std::wstring command = L"\"" + exe.wstring() + L"\" -m \"" + weights.wstring() +
        L"\" -l ru -np -nt -t 8 -bs 1 -bo 1 -nf -f \"" + audio.path.wstring() + L"\"" + (cpu ? L" -ng" : L"");
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = empty.value;
    startup.hStdOutput = output.value;
    startup.hStdError = errors.value;
    PROCESS_INFORMATION process{};
    std::cout << "Распознаю речь..." << std::endl;
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                        nullptr, exe.parent_path().c_str(), &startup, &process))
        throw std::runtime_error("Не удалось запустить Whisper: " + std::to_string(GetLastError()));
    Handle worker(process.hProcess), thread(process.hThread);
    if (WaitForSingleObject(worker.value, 120000) != WAIT_OBJECT_0) {
        TerminateProcess(worker.value, 1);
        WaitForSingleObject(worker.value, 3000);
        throw std::runtime_error("Whisper не ответил за 120 секунд.");
    }
    DWORD code{};
    if (!GetExitCodeProcess(worker.value, &code) || code)
        throw std::runtime_error("Ошибка Whisper: " + std::to_string(code));
    rewindFile(output.value);
    std::string result(8192, 0);
    DWORD bytes{};
    if (!ReadFile(output.value, result.data(), DWORD(result.size()), &bytes, nullptr) || bytes == result.size())
        throw std::runtime_error("Ошибка или слишком длинный ответ Whisper.");
    result.resize(bytes);
    for (char& ch : result) if (static_cast<unsigned char>(ch) < 32) ch = ' ';
    result.erase(0, result.find_first_not_of(' '));
    result.erase(result.find_last_not_of(' ') + 1);
    if (result.empty() || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, result.data(), int(result.size()), nullptr, 0))
        throw std::runtime_error("Речь не распознана.");
    return result;
}
