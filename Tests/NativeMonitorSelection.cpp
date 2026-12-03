// The release test drives the compiled editor through the same accessibility
// tree and keyboard navigation available to the host. No test hooks enter the VST3.
#include <windows.h>
#include <UIAutomation.h>
#include <wrl/client.h>
#include <atomic>
#include <chrono>
#include <stdexcept>
#include <string>
#include <thread>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

namespace
{
using Microsoft::WRL::ComPtr;

void checked(HRESULT result, const char* what)
{
    if (FAILED(result)) throw std::runtime_error(what);
}

ComPtr<IUIAutomationElement> findNamed(IUIAutomation& automation, IUIAutomationElement& root, const wchar_t* name)
{
    VARIANT property {};
    property.vt = VT_BSTR;
    property.bstrVal = SysAllocString(name);
    ComPtr<IUIAutomationCondition> condition;
    const auto status = automation.CreatePropertyCondition(UIA_NamePropertyId, property, &condition);
    VariantClear(&property);
    checked(status, "Could not create the editor accessibility query");
    for (int attempt = 0; attempt < 40; ++attempt)
    {
        ComPtr<IUIAutomationElement> result;
        if (SUCCEEDED(root.FindFirst(TreeScope_Descendants, condition.Get(), &result)) && result) return result;
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    return {};
}

std::wstring currentValue(IUIAutomationValuePattern& value)
{
    BSTR current = nullptr;
    checked(value.get_CurrentValue(&current), "Could not read the compiled source selector");
    std::wstring result = current ? current : L"";
    SysFreeString(current);
    return result;
}

void choose(HWND host, int choice)
{
    checked(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "Could not initialise editor accessibility");
    struct Shutdown { ~Shutdown() { CoUninitialize(); } } scope;
    ComPtr<IUIAutomation> automation;
    checked(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation)),
            "Windows UI Automation is unavailable");
    ComPtr<IUIAutomationElement> root;
    checked(automation->ElementFromHandle(host, &root), "Could not open the compiled editor accessibility tree");
    if (choice == 6)
    {
        auto effects = findNamed(*automation.Get(), *root.Get(), L"Effects");
        if (!effects) throw std::runtime_error("Compiled Effects tab not found");
        ComPtr<IUIAutomationInvokePattern> effectsAction;
        checked(effects->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&effectsAction)), "Effects tab is not invokable");
        checked(effectsAction->Invoke(), "Could not open Effects");
        auto eq = findNamed(*automation.Get(), *root.Get(), L"EQ");
        if (!eq) throw std::runtime_error("Compiled EQ subview not found");
        ComPtr<IUIAutomationInvokePattern> eqAction;
        checked(eq->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&eqAction)), "EQ subview is not invokable");
        checked(eqAction->Invoke(), "Could not open the EQ subview");
        if (!findNamed(*automation.Get(), *root.Get(), L"Pre-EQ spectrum"))
            throw std::runtime_error("Compiled EQ spectrum control not found");
        return;
    }
    auto tab = findNamed(*automation.Get(), *root.Get(), L"Live");
    if (!tab) throw std::runtime_error("Compiled Live tab was absent from the accessibility tree");
    ComPtr<IUIAutomationInvokePattern> invoke;
    checked(tab->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke)), "Compiled Live tab is not invokable");
    checked(invoke->Invoke(), "Could not open the compiled Live tab");
    auto combo = findNamed(*automation.Get(), *root.Get(), L"Monitor Source");
    if (!combo) throw std::runtime_error("Compiled source selector was absent from the accessibility tree");
    ComPtr<IUIAutomationValuePattern> value;
    checked(combo->GetCurrentPatternAs(UIA_ValuePatternId, IID_PPV_ARGS(&value)), "Compiled source selector has no accessible value");
    constexpr const wchar_t* names[] {L"Oscillator A", L"Oscillator B", L"Pre-FX", L"Post-FX", L"Final Output"};
    if (currentValue(*value.Get()) != names[4]) throw std::runtime_error("Compiled Live source did not default to Final Output");
    if (choice == 5) return;
    checked(combo->SetFocus(), "Could not focus the compiled source selector");
    const auto child = FindWindowExW(host, nullptr, nullptr, nullptr);
    if (child == nullptr) throw std::runtime_error("Compiled editor child window is missing");
    for (int index = 4; index >= choice; --index)
    {
        PostMessageW(child, WM_KEYDOWN, VK_UP, 1);
        PostMessageW(child, WM_KEYUP, VK_UP, 0xc0000001);
        for (int attempt = 0; attempt < 30 && currentValue(*value.Get()) != names[index - 1]; ++attempt)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        if (currentValue(*value.Get()) != names[index - 1])
            throw std::runtime_error("Compiled source selection did not respond to keyboard navigation");
    }
}
}

void selectCompiledMonitorSource(void* window, int choice)
{
    std::atomic<bool> done {false};
    std::exception_ptr failure;
    std::thread driver([&]
    {
        try { choose(static_cast<HWND>(window), choice); }
        catch (...) { failure = std::current_exception(); }
        done.store(true, std::memory_order_release);
    });
    while (!done.load(std::memory_order_acquire))
    {
        MSG message {};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    driver.join();
    if (failure) std::rethrow_exception(failure);
}

void setCompiledCharacterMacro(void* window, double position)
{
    std::atomic<bool> done {false};
    std::exception_ptr failure;
    std::thread driver([&]
    {
        try
        {
            checked(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "Could not initialise macro accessibility");
            struct Shutdown { ~Shutdown() { CoUninitialize(); } } scope;
            ComPtr<IUIAutomation> automation;
            checked(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation)),
                    "Macro accessibility is unavailable");
            ComPtr<IUIAutomationElement> root;
            checked(automation->ElementFromHandle(static_cast<HWND>(window), &root), "Could not open macro accessibility tree");
            auto knob = findNamed(*automation.Get(), *root.Get(), L"Character");
            if (!knob) throw std::runtime_error("Compiled Character macro was absent from the accessibility tree");
            ComPtr<IUIAutomationRangeValuePattern> range;
            checked(knob->GetCurrentPatternAs(UIA_RangeValuePatternId, IID_PPV_ARGS(&range)),
                    "Compiled Character macro was not adjustable");
            checked(range->SetValue(position), "Could not move compiled Character macro");
        }
        catch (...) { failure = std::current_exception(); }
        done.store(true, std::memory_order_release);
    });
    const auto pump = []
    {
        MSG message {};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    };
    while (!done.load(std::memory_order_acquire)) pump();
    driver.join();
    for (int i = 0; i < 50; ++i) pump();
    if (failure) std::rethrow_exception(failure);
}
