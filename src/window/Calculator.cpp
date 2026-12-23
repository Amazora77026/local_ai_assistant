#include "window/Calculator.h"
#include "window/WindowManager.h"
#include "ConsoleInput.h"
#include <ole2.h>
#include <UIAutomation.h>
#include <wrl/client.h>
#include <map>

namespace {
using Microsoft::WRL::ComPtr;
struct Apartment {
    HRESULT status = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Apartment() { if (SUCCEEDED(status)) CoUninitialize(); }
};

ComPtr<IUIAutomationInvokePattern> findDigit(IUIAutomation* ui, HWND window, char digit) {
    ComPtr<IUIAutomationElement> root, button;
    ComPtr<IUIAutomationCondition> condition;
    ComPtr<IUIAutomationInvokePattern> invoke;
    if (FAILED(ui->ElementFromHandle(window, &root))) return {};
    static const std::map<char,std::wstring> operators{
        {'-', L"minusButton"}, {'+', L"plusButton"}, {'*', L"multiplyButton"},
        {'/', L"divideButton"}, {'=', L"equalButton"}
    };
    std::wstring id = operators.contains(digit) ? operators.at(digit) : L"num" + std::to_wstring(digit - '0') + L"Button";
    VARIANT value{};
    value.vt = VT_BSTR;
    value.bstrVal = SysAllocString(id.c_str());
    auto hr = ui->CreatePropertyCondition(UIA_AutomationIdPropertyId, value, &condition);
    VariantClear(&value);
    if (FAILED(hr) || FAILED(root->FindFirst(TreeScope_Descendants, condition.Get(), &button)) || !button)
        return {};
    BOOL enabled = FALSE;
    if (FAILED(button->get_CurrentIsEnabled(&enabled)) || !enabled) return {};
    int pid{};
    if (FAILED(button->get_CurrentProcessId(&pid))) return {};
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    wchar_t path[1024]{};
    DWORD size = 1024;
    BOOL ok = QueryFullProcessImageNameW(process, 0, path, &size);
    CloseHandle(process);
    auto file = wcsrchr(path, L'\\');
    if (!ok || !file || (_wcsicmp(file+1, L"CalculatorApp.exe") && _wcsicmp(file+1, L"Calculator.exe")))
        return {};
    if (FAILED(button->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke)))) return {};
    return invoke;
}
}

ToolResult Calculator::enterDigits(const std::string& digits) {
    const bool operation = digits.size() >= 3 && digits.back() == '=' &&
        std::string("+-*/").find(digits.front()) != std::string::npos;
    auto number = operation ? digits.substr(1,digits.size()-2) : digits;
    if (digits.starts_with("/") && number.find_first_not_of('0') == std::string::npos)
        return {false,"На ноль делить нельзя."};
    if (number.empty() || number.size() > 16 || number.find_first_not_of("0123456789") != std::string::npos)
        return {false, "Поддерживаются только 1–16 цифр."};
    Apartment com;
    ComPtr<IUIAutomation> ui;
    if (FAILED(com.status) || FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr,
            CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&ui)))) return {false, "UI Automation недоступна."};
    std::vector<WindowManager::Target> candidates;
    for (auto& w : WindowManager::list()) {
        if (w.title != L"Калькулятор" && w.title != L"Calculator") continue;
        if (findDigit(ui.Get(), w.window, digits.front())) candidates.push_back(w);
    }
    if (candidates.empty()) return {false, "Нет доступных кнопок. Откройте Калькулятор Windows в обычном режиме."};
    size_t index=1;
    if (candidates.size()>1) {
        for (size_t i=0;i<candidates.size();++i)
            std::cout << i+1 << ". " << WindowManager::label(candidates[i]) << '\n';
        std::cout << "Номер калькулятора, Enter — отмена: " << std::flush;
        std::string answer;
        if (!readLineUtf8(answer) || answer.empty() || answer.size()>5 ||
            answer.find_first_not_of("0123456789")!=std::string::npos ||
            !(index=std::stoul(answer)) || index>candidates.size()) return {false,"Отменено."};
    }
    const auto& w = candidates[index-1];
    std::map<char, ComPtr<IUIAutomationInvokePattern>> buttons;
    for (char c : digits) {
        if (buttons.contains(c)) continue;
        buttons[c] = findDigit(ui.Get(), w.window, c);
        if (!buttons[c]) return {false, "Кнопка недоступна."};
    }
    if (WindowManager::inspect(w.window).pid != w.pid) return {false, "Окно изменилось."};
    for (char c : digits) {
        if (FAILED(buttons.at(c)->Invoke())) return {false, "Ввод прерван. Проверьте показания калькулятора."};
    }
    return {true, "Калькулятору отправлено " + digits};
}
