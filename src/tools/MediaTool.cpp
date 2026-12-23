#include "agent/ToolRegistry.h"
#include <windows.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <wrl/client.h>
#include <charconv>
#include <cmath>

namespace {
struct Apartment {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Apartment() { if (SUCCEEDED(hr)) CoUninitialize(); }
};

class MediaTool final : public Tool {
public:
    std::string name() const override { return "media_control"; }
    std::string description() const override {
        return "Громкость 35%, громче, тише, выключи звук, включи звук, пауза, следующий или предыдущий трек.";
    }
    // Only explicit commands may change the system volume or playback.
    bool routable() const override { return false; }
    std::string args_schema() const override {
        return R"({"type":"object","properties":{"action":{"type":"string","enum":["status","set","up","down","mute","unmute","toggle","next","previous"]},"percent":{"type":"integer"}},"required":["action"]})";
    }
    DirectCall match(const std::string&, const std::string& text, bool) const override {
        static const std::map<std::string,std::string> actions{
            {"громкость","status"},{"какая громкость","status"},{"покажи громкость","status"},
            {"громче","up"},{"сделай громче","up"},{"тише","down"},{"сделай тише","down"},
            {"выключи звук","mute"},{"отключи звук","mute"},{"включи звук","unmute"},
            {"пауза","toggle"},{"пауза музыка","toggle"},{"пауза или воспроизведение","toggle"},
            {"следующий трек","next"},{"предыдущий трек","previous"}
        };
        auto s = text;
        if (s.ends_with('?')) s.pop_back();
        if (auto it = actions.find(s); it != actions.end()) return {{{"action",it->second}},{}};
        for (std::string prefix : {"громкость ", "установи громкость ", "поставь громкость ", "сделай громкость "}) {
            if (!s.starts_with(prefix)) continue;
            auto value = s.substr(prefix.size());
            if (value.starts_with("на ")) value.erase(0, std::string("на ").size());
            for (std::string suffix : {" %","%"," процентов"," процента"," процент"})
                if (value.ends_with(suffix)) { value.resize(value.size()-suffix.size()); break; }
            int percent{};
            auto end = value.data()+value.size();
            auto parsed = std::from_chars(value.data(),end,percent);
            if (parsed.ec != std::errc{} || parsed.ptr != end) percent = -1;
            return {{{"action","set"},{"percent",percent}},{}};
        }
        return {};
    }

    ToolResult execute(const nlohmann::json& args, const ToolContext& ctx) override {
        if (!ctx.direct) return {false,"Уточните команду управления звуком."};
        if (args.at("action") == "set" && (!args.contains("percent") || args.at("percent") < 0 || args.at("percent") > 100))
            return {false,"Укажите громкость от 0 до 100 цифрами."};
        return Tool::execute(args,ctx);
    }

    ToolResult invoke(const nlohmann::json& args) override {
        auto action = args.at("action").get<std::string>();
        if (action=="toggle" || action=="next" || action=="previous") {
            INPUT keys[2]{};
            keys[0].type = INPUT_KEYBOARD;
            keys[0].ki.wVk = action=="toggle" ? VK_MEDIA_PLAY_PAUSE :
                             action=="next" ? VK_MEDIA_NEXT_TRACK : VK_MEDIA_PREV_TRACK;
            keys[0].ki.dwFlags = KEYEVENTF_EXTENDEDKEY;
            keys[1]=keys[0];
            keys[1].ki.dwFlags |= KEYEVENTF_KEYUP;
            if (SendInput(2,keys,sizeof(INPUT)) != 2) return {false,"Не удалось передать медиаклавишу."};
            return {true,"Медиакоманда отправлена."};
        }
        Apartment apartment;
        Microsoft::WRL::ComPtr<IMMDeviceEnumerator> devices;
        Microsoft::WRL::ComPtr<IMMDevice> device;
        Microsoft::WRL::ComPtr<IAudioEndpointVolume> volume;
        if ((FAILED(apartment.hr) && apartment.hr != RPC_E_CHANGED_MODE) ||
            FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices))) ||
            FAILED(devices->GetDefaultAudioEndpoint(eRender,eMultimedia,&device)) ||
            FAILED(device->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_ALL,nullptr,
                                    reinterpret_cast<void**>(volume.GetAddressOf()))))
            return {false,"Устройство вывода звука недоступно."};
        HRESULT hr=S_OK;
        if (action=="mute" || action=="unmute") hr=volume->SetMute(action=="mute",nullptr);
        else if (action=="up") hr=volume->VolumeStepUp(nullptr);
        else if (action=="down") hr=volume->VolumeStepDown(nullptr);
        else if (action=="set") hr=volume->SetMasterVolumeLevelScalar(args.at("percent").get<float>()/100.f,nullptr);
        float level{};
        BOOL muted{};
        if (FAILED(hr) || FAILED(volume->GetMasterVolumeLevelScalar(&level)) || FAILED(volume->GetMute(&muted)))
            return {false,"Ошибка управления звуком."};
        return {true,"Громкость: "+std::to_string(std::lround(level*100))+"%"+(muted?" (звук выключен)":"")};
    }
};
}
REGISTER_TOOL(MediaTool)
