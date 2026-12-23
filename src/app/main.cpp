#include "app/Application.h"
#include "core/Error.h"
#include "desktop/Autostart.h"

#include <shellapi.h>

#include <string_view>

namespace {

using namespace costume;

constexpr wchar_t kInstanceMutex[] = L"Local\\CostumeTheme.Instance";

struct CommandLine {
    LaunchOptions options;
    bool quit = false;
};

CommandLine ParseCommandLine() {
    CommandLine result;
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 1; arguments && i < count; ++i) {
        const std::wstring_view argument = arguments[i];
        result.quit |= argument == L"--quit";
        result.options.preview |= argument == L"--preview";
        result.options.atSignIn |= argument == autostart::kStartupArgument;
        result.options.openSettings |= argument == L"--settings";
    }
    LocalFree(arguments);
    return result;
}

void SendToRunningInstance(RemoteCommand command) {
    const HWND controller = FindWindowW(kControllerClass, nullptr);
    if (!controller) {
        return;
    }
    DWORD process = 0;
    GetWindowThreadProcessId(controller, &process);
    AllowSetForegroundWindow(process);
    PostMessageW(controller, RemoteCommandMessage(), static_cast<WPARAM>(command), 0);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    // Libraries may only come from the system directory, never from the folder the program was started in.
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    HeapSetInformation(nullptr, HeapEnableTerminationOnCorruption, nullptr, 0);

    const auto commandLine = ParseCommandLine();
    const costume::UniqueHandle instance(CreateMutexW(nullptr, FALSE, kInstanceMutex));
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        SendToRunningInstance(commandLine.quit ? RemoteCommand::Quit : RemoteCommand::OpenSettings);
        return 0;
    }
    if (commandLine.quit || FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        return 0;
    }

    int result = 1;
    try {
        Application application(commandLine.options);
        result = application.Run();
    } catch (const HResultError& error) {
        OutputDebugStringA(error.what());
    }
    CoUninitialize();
    return result;
}
