#include "voice/InputBinder.h"

#include <QMetaObject>
#include <QStringList>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#ifdef GENXRACE_HAVE_SDL3
#include <SDL3/SDL.h>
#endif

#include <set>

namespace genxrace {

namespace {

QString keyName(int vk)
{
#ifdef Q_OS_WIN
    UINT scan = MapVirtualKeyW(UINT(vk), MAPVK_VK_TO_VSC);
    switch (vk) {
    case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN: case VK_PRIOR: case VK_NEXT:
    case VK_END: case VK_HOME: case VK_INSERT: case VK_DELETE: case VK_RCONTROL: case VK_RMENU:
        scan |= 0x100; // extended keys
        break;
    default:
        break;
    }
    wchar_t name[64] = {};
    if (GetKeyNameTextW(LONG(scan << 16), name, 64) > 0)
        return QString::fromWCharArray(name);
#endif
    return QStringLiteral("key %1").arg(vk);
}

} // namespace

QString InputBinding::buttonText() const
{
    if (kind == QLatin1String("keyboard"))
        return QStringLiteral("Key %1").arg(keyName(button));
    if (kind == QLatin1String("joystick"))
        return QStringLiteral("Button %1").arg(button + 1);
    return QStringLiteral("Not set");
}

QString InputBinding::fullText() const
{
    if (!isValid())
        return QStringLiteral("Not set");
    if (kind == QLatin1String("keyboard"))
        return QStringLiteral("Keyboard, %1").arg(keyName(button));
    return QStringLiteral("%1, button %2").arg(device.isEmpty() ? QStringLiteral("Controller") : device).arg(button + 1);
}

QString InputBinding::serialize() const
{
    if (!isValid())
        return QString();
    return QStringList{kind, guid, QString::number(button), device}.join(QLatin1Char('|'));
}

InputBinding InputBinding::parse(const QString &text)
{
    InputBinding b;
    const QStringList parts = text.split(QLatin1Char('|'));
    if (parts.size() < 3)
        return b;
    b.kind = parts.at(0);
    b.guid = parts.at(1);
    bool ok = false;
    b.button = parts.at(2).toInt(&ok);
    if (!ok)
        b.button = -1;
    if (parts.size() > 3)
        b.device = parts.mid(3).join(QLatin1Char('|'));
    return b;
}

InputBinder::InputBinder(QObject *parent)
    : QObject(parent)
{
}

InputBinder::~InputBinder()
{
    stop();
}

bool InputBinder::hasJoystickSupport()
{
#ifdef GENXRACE_HAVE_SDL3
    return true;
#else
    return false;
#endif
}

void InputBinder::start()
{
    if (m_running)
        return;
    m_running = true;
#ifdef GENXRACE_HAVE_SDL3
    m_sdl = std::thread([this] { sdlLoop(); });
#endif
#ifdef Q_OS_WIN
    m_raw = std::thread([this] { rawLoop(); });
#endif
}

void InputBinder::stop()
{
    if (!m_running)
        return;
    m_running = false;
#ifdef Q_OS_WIN
    if (void *w = m_rawWindow.load())
        PostMessageW(static_cast<HWND>(w), WM_CLOSE, 0, 0);
#endif
    if (m_sdl.joinable())
        m_sdl.join();
    if (m_raw.joinable())
        m_raw.join();
}

void InputBinder::beginCapture()
{
    m_capturing = true;
}

void InputBinder::endCapture()
{
    m_capturing = false;
}

void InputBinder::onButton(const InputBinding &b, bool down)
{
    if (m_capturing) {
        if (down)
            emit captured(b.serialize(), b.fullText());
        return;
    }
    if (!m_enabled || !m_binding.isValid() || !m_binding.matches(b))
        return;
    if (down && !m_down) {
        m_down = true;
        emit pressed();
    } else if (!down && m_down) {
        m_down = false;
        emit released();
    }
}

void InputBinder::sdlLoop()
{
#ifdef GENXRACE_HAVE_SDL3
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_JOYSTICK))
        return;
    while (m_running) {
        SDL_Event e;
        if (!SDL_WaitEventTimeout(&e, 250))
            continue;
        switch (e.type) {
        case SDL_EVENT_JOYSTICK_ADDED:
            SDL_OpenJoystick(e.jdevice.which);
            break;
        case SDL_EVENT_JOYSTICK_REMOVED:
            if (SDL_Joystick *j = SDL_GetJoystickFromID(e.jdevice.which))
                SDL_CloseJoystick(j);
            break;
        case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
        case SDL_EVENT_JOYSTICK_BUTTON_UP: {
            InputBinding b;
            b.kind = QStringLiteral("joystick");
            char guid[64] = {};
            SDL_GUIDToString(SDL_GetJoystickGUIDForID(e.jbutton.which), guid, sizeof(guid));
            b.guid = QString::fromLatin1(guid);
            const char *name = SDL_GetJoystickNameForID(e.jbutton.which);
            b.device = name ? QString::fromUtf8(name) : QString();
            b.button = e.jbutton.button;
            const bool down = e.type == SDL_EVENT_JOYSTICK_BUTTON_DOWN;
            QMetaObject::invokeMethod(this, [this, b, down] { onButton(b, down); }, Qt::QueuedConnection);
            break;
        }
        default:
            break;
        }
    }
    SDL_Quit();
#endif
}

#ifdef Q_OS_WIN
namespace {

LRESULT CALLBACK rawWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_CLOSE) {
        DestroyWindow(hwnd);
        return 0;
    }
    if (msg == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace
#endif

void InputBinder::rawLoop()
{
#ifdef Q_OS_WIN
    const wchar_t *cls = L"GenXRaceRawInput";
    WNDCLASSW wc{};
    wc.lpfnWndProc = rawWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = cls;
    RegisterClassW(&wc);
    // A hidden ordinary window: Raw Input with RIDEV_INPUTSINK delivers keys to it while another
    // program (AC) has focus.
    HWND hwnd = CreateWindowExW(0, cls, L"", 0, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd)
        return;
    m_rawWindow = hwnd;
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = 0x01;
    rid.usUsage = 0x06; // keyboard
    rid.dwFlags = RIDEV_INPUTSINK;
    rid.hwndTarget = hwnd;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));

    std::set<int> down;
    MSG msg;
    while (m_running && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_INPUT) {
            UINT size = 0;
            GetRawInputData(reinterpret_cast<HRAWINPUT>(msg.lParam), RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
            if (size > 0 && size <= 1024) {
                alignas(8) unsigned char buf[1024];
                if (GetRawInputData(reinterpret_cast<HRAWINPUT>(msg.lParam), RID_INPUT, buf, &size,
                                    sizeof(RAWINPUTHEADER)) == size) {
                    const RAWINPUT *ri = reinterpret_cast<const RAWINPUT *>(buf);
                    if (ri->header.dwType == RIM_TYPEKEYBOARD) {
                        const int vk = ri->data.keyboard.VKey;
                        const bool isUp = (ri->data.keyboard.Flags & RI_KEY_BREAK) != 0;
                        // Key repeat sends more downs; only the first counts.
                        const bool changed = isUp ? down.erase(vk) > 0 : down.insert(vk).second;
                        if (vk > 0 && vk < 255 && changed) {
                            InputBinding b;
                            b.kind = QStringLiteral("keyboard");
                            b.device = QStringLiteral("Keyboard");
                            b.button = vk;
                            QMetaObject::invokeMethod(this, [this, b, isUp] { onButton(b, !isUp); },
                                                      Qt::QueuedConnection);
                        }
                    }
                }
            }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    m_rawWindow = nullptr;
    UnregisterClassW(cls, wc.hInstance);
#endif
}

} // namespace genxrace
