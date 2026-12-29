// drive: scripted keyboard input and window screenshots for test runs (Windows only).
//
// Usage: drive <window title substring, or =whole title> <script> <output folder>
//
// Script lines (blank lines and lines starting with # are ignored):
//   sleep SECONDS            wait (fractions allowed)
//   press KEY [MS]           key down, wait MS (default 200), key up
//   hold KEY / release KEY   key down / key up
//   click FX FY              left click at a fraction of the client area
//   move FX FY               move the mouse pointer to a fraction of the client area
//   mmove DX DY              relative mouse motion in pixels (what a locked pointer reads)
//   shot NAME                save the window's client area as <output>/NAME.png
//   wait_window SECONDS      wait up to SECONDS for the window to appear
// KEY is a virtual-key name: a letter or digit, space, return, tab, escape, up, down,
// left, right, shift, backspace, lmb, rmb (clicked at the window middle) or 0xNN. Keys go to the game as scan codes (SDL reads
// scan codes), after bringing the window to the foreground.
#define NOMINMAX
#include <windows.h>
#include <wincodec.h>

#include <chrono>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

struct Search {
    std::wstring needle;
    HWND found = nullptr;
};

BOOL CALLBACK enumWindow(HWND window, LPARAM param) {
    auto* search = reinterpret_cast<Search*>(param);
    if (!IsWindowVisible(window)) return TRUE;
    wchar_t title[512]{};
    GetWindowTextW(window, title, 512);
    if (!title[0]) return TRUE;
    // "=Title" is the whole title, so that no other window with the word in it gets the keys.
    const bool match = search->needle.starts_with(L"=") ? search->needle.substr(1) == title
                                                        : std::wstring(title).find(search->needle) != std::wstring::npos;
    if (match) {
        search->found = window;
        return FALSE;
    }
    return TRUE;
}

HWND findWindow(const std::wstring& needle) {
    Search search{needle};
    EnumWindows(enumWindow, reinterpret_cast<LPARAM>(&search));
    return search.found;
}

WORD virtualKey(std::string name) {
    for (auto& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (name.size() == 1 && std::isalnum(static_cast<unsigned char>(name[0])))
        return WORD(std::toupper(static_cast<unsigned char>(name[0])));
    if (name.size() >= 2 && name.size() <= 3 && name[0] == 'f' && std::isdigit(static_cast<unsigned char>(name[1])))
        return WORD(VK_F1 + std::atoi(name.c_str() + 1) - 1);
    if (name.rfind("0x", 0) == 0) return WORD(std::strtoul(name.c_str(), nullptr, 16));
    struct { const char* name; WORD key; } table[] = {
        {"space", VK_SPACE}, {"return", VK_RETURN}, {"enter", VK_RETURN}, {"tab", VK_TAB},
        {"escape", VK_ESCAPE}, {"up", VK_UP}, {"down", VK_DOWN}, {"left", VK_LEFT},
        {"right", VK_RIGHT}, {"shift", VK_SHIFT}, {"backspace", VK_BACK},
        {"lmb", VK_LBUTTON}, {"rmb", VK_RBUTTON},
    };
    for (const auto& entry : table)
        if (name == entry.name) return entry.key;
    std::fprintf(stderr, "unknown key %s\n", name.c_str());
    return 0;
}

// Puts the window in front. Windows refuses SetForegroundWindow to a process that did not get
// the last input event (the foreground lock, e.g. when nobody touched the machine for a
// while); a synthetic Alt tap lifts it.
void focusWindow(HWND window) {
    if (!window || GetForegroundWindow() == window) return;
    INPUT alt[2]{};
    alt[0].type = alt[1].type = INPUT_KEYBOARD;
    alt[0].ki.wVk = alt[1].ki.wVk = VK_MENU;
    alt[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, alt, sizeof(INPUT));
    if (IsIconic(window)) ShowWindow(window, SW_RESTORE);
    SetForegroundWindow(window);
    BringWindowToTop(window);
    for (int i = 0; i < 20 && GetForegroundWindow() != window; ++i) Sleep(25);
    if (GetForegroundWindow() != window) std::printf("warning: the game window is not in front\n");
}

void sendKey(HWND window, WORD key, bool down) {
    if (!key) return;
    focusWindow(window);
    // Never type into another program. Letting go of a key is always right.
    if (down && (!window || GetForegroundWindow() != window)) {
        std::printf("not in front, stopped\n");
        std::exit(2);
    }
    if (key == VK_LBUTTON || key == VK_RBUTTON) {
        // Mouse buttons are clicked at the middle of the window's client area.
        RECT client{};
        GetClientRect(window, &client);
        POINT middle{client.right / 2, client.bottom / 2};
        ClientToScreen(window, &middle);
        SetCursorPos(middle.x, middle.y);
        INPUT click{};
        click.type = INPUT_MOUSE;
        click.mi.dwFlags = key == VK_LBUTTON ? (down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP)
                                             : (down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP);
        SendInput(1, &click, sizeof(click));
        return;
    }
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wScan = WORD(MapVirtualKeyW(key, MAPVK_VK_TO_VSC));
    input.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP);
    if (key == VK_UP || key == VK_DOWN || key == VK_LEFT || key == VK_RIGHT) input.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    SendInput(1, &input, sizeof(input));
}

// Writes 32-bit BGRA pixels as a PNG through the Windows Imaging Component.
bool writePng(const std::string& path, UINT width, UINT height, UINT stride, std::vector<unsigned char>& pixels) {
    IWICImagingFactory* factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
        return false;
    const std::wstring widePath(path.begin(), path.end());
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    bool ok = SUCCEEDED(factory->CreateStream(&stream)) &&
              SUCCEEDED(stream->InitializeFromFilename(widePath.c_str(), GENERIC_WRITE)) &&
              SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
              SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache)) &&
              SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
              SUCCEEDED(frame->SetSize(width, height));
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    ok = ok && SUCCEEDED(frame->SetPixelFormat(&format)) &&
         SUCCEEDED(frame->WritePixels(height, stride, UINT(pixels.size()), pixels.data())) &&
         SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    if (frame) frame->Release();
    if (encoder) encoder->Release();
    if (stream) stream->Release();
    factory->Release();
    return ok;
}

bool saveShot(HWND window, const std::string& path) {
    RECT client{};
    if (!window || !GetClientRect(window, &client)) return false;
    const int width = client.right, height = client.bottom;
    if (width <= 0 || height <= 0) return false;
    HDC screen = GetDC(nullptr);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, width, height);
    HGDIOBJ old = SelectObject(memory, bitmap);
    // Only the game window, never the screen: other windows may cover it. PW_CLIENTONLY |
    // PW_RENDERFULLCONTENT reads the swap chain at its own size, so run.ps1 makes the video
    // mode (the swap chain size) equal to the window size.
    PrintWindow(window, memory, 0x1 | 0x2);
    // Top-down 32-bit pixels for WIC.
    BITMAPINFOHEADER header{};
    header.biSize = sizeof(header);
    header.biWidth = width;
    header.biHeight = -height;
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;
    const UINT stride = UINT(width) * 4;
    std::vector<unsigned char> pixels(size_t(stride) * height);
    GetDIBits(memory, bitmap, 0, height, pixels.data(), reinterpret_cast<BITMAPINFO*>(&header), DIB_RGB_COLORS);
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 0xFF;
    return writePng(path, UINT(width), UINT(height), stride, pixels);
}

void sleepSeconds(double seconds) {
    std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<long long>(seconds * 1000)));
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: drive <window title substring> <script> <output folder>\n");
        return 64;
    }
    const std::string titleUtf8 = argv[1];
    const std::wstring title(titleUtf8.begin(), titleUtf8.end());
    std::ifstream script(argv[2]);
    if (!script) {
        std::fprintf(stderr, "cannot open %s\n", argv[2]);
        return 1;
    }
    const std::string output = argv[3];
    CreateDirectoryA(output.c_str(), nullptr);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    // Physical pixels: without this, window rectangles are scaled on high-DPI displays.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HWND window = findWindow(title);
    const auto start = std::chrono::steady_clock::now();
    std::string line;
    while (std::getline(script, line)) {
        std::istringstream words(line);
        std::string command, argument;
        words >> command >> argument;
        if (command.empty() || command[0] == '#') continue;
        if (!window || !IsWindow(window)) window = findWindow(title);
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("[%7.1f] %s\n", now, line.c_str());
        std::fflush(stdout);
        if (command == "sleep") {
            sleepSeconds(std::atof(argument.c_str()));
        } else if (command == "wait_window") {
            const double limit = std::atof(argument.c_str());
            for (double waited = 0; !window && waited < limit; waited += 0.5) {
                sleepSeconds(0.5);
                window = findWindow(title);
            }
            if (!window) std::printf("window not found\n");
        } else if (command == "press") {
            int ms = 200;
            words >> ms;
            const WORD key = virtualKey(argument);
            sendKey(window, key, true);
            std::this_thread::sleep_for(std::chrono::milliseconds(ms));
            sendKey(window, key, false);
        } else if (command == "mmove") {
            // mmove DX DY: relative mouse motion in pixels (raw input), in 10 steps over 150 ms.
            int dx = std::atoi(argument.c_str()), dy = 0;
            words >> dy;
            focusWindow(window);
            for (int step = 0; step < 10; ++step) {
                INPUT motion{};
                motion.type = INPUT_MOUSE;
                motion.mi.dx = dx * (step + 1) / 10 - dx * step / 10;
                motion.mi.dy = dy * (step + 1) / 10 - dy * step / 10;
                motion.mi.dwFlags = MOUSEEVENTF_MOVE;
                SendInput(1, &motion, sizeof(motion));
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
            }
        } else if (command == "wheel") {  // wheel <ticks, negative = down>, over the middle of the window
            focusWindow(window);
            RECT client{};
            GetClientRect(window, &client);
            POINT to{client.right / 2, client.bottom / 2};
            ClientToScreen(window, &to);
            SetCursorPos(to.x, to.y);
            sleepSeconds(0.1);
            const int ticks = std::atoi(argument.c_str());
            for (int i = 0; i < std::abs(ticks) && GetForegroundWindow() == window; ++i) {
                INPUT turn{};
                turn.type = INPUT_MOUSE;
                turn.mi.dwFlags = MOUSEEVENTF_WHEEL;
                turn.mi.mouseData = DWORD(ticks > 0 ? WHEEL_DELTA : -WHEEL_DELTA);
                SendInput(1, &turn, sizeof(INPUT));
                sleepSeconds(0.05);
            }
        } else if (command == "click") {
            double fx = std::atof(argument.c_str()), fy = 0.5;
            words >> fy;
            focusWindow(window);
            RECT client{};
            GetClientRect(window, &client);
            POINT to{LONG(fx * client.right), LONG(fy * client.bottom)};
            ClientToScreen(window, &to);
            SetCursorPos(to.x, to.y);
            sleepSeconds(0.15);
            if (GetForegroundWindow() != window) { std::printf("not in front, no click\n"); continue; }
            INPUT clicks[2]{};
            clicks[0].type = clicks[1].type = INPUT_MOUSE;
            clicks[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
            clicks[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
            SendInput(1, &clicks[0], sizeof(INPUT));
            sleepSeconds(0.08);
            SendInput(1, &clicks[1], sizeof(INPUT));
        } else if (command == "move") {
            // move FX FY: pointer to a fraction of the client area, in a few steps (motion events).
            double fx = std::atof(argument.c_str()), fy = 0.5;
            words >> fy;
            focusWindow(window);
            RECT client{};
            GetClientRect(window, &client);
            POINT from{};
            GetCursorPos(&from);
            POINT to{LONG(fx * client.right), LONG(fy * client.bottom)};
            ClientToScreen(window, &to);
            for (int step = 1; step <= 10; ++step) {
                SetCursorPos(from.x + (to.x - from.x) * step / 10, from.y + (to.y - from.y) * step / 10);
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
            }
        } else if (command == "hold") {
            sendKey(window, virtualKey(argument), true);
        } else if (command == "release") {
            sendKey(window, virtualKey(argument), false);
        } else if (command == "shot") {
            const std::string path = output + "/" + argument + ".png";
            if (!saveShot(window, path)) std::printf("shot failed: %s\n", path.c_str());
        } else {
            std::fprintf(stderr, "unknown command %s\n", command.c_str());
        }
    }
    return 0;
}
