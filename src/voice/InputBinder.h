#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <thread>

namespace genxrace {

// A push-to-talk button: a joystick button (wheel, button box, controller) stored by device GUID
// and button index so it survives replugging, or a keyboard key (any keyboard).
struct InputBinding
{
    QString kind;   // "joystick", "keyboard", or empty when unbound
    QString guid;   // SDL joystick GUID
    QString device; // name to show
    int button = -1; // joystick button index, or Windows virtual-key code

    bool isValid() const { return !kind.isEmpty() && button >= 0; }
    bool matches(const InputBinding &o) const
    {
        return kind == o.kind && button == o.button && (kind == QLatin1String("keyboard") || guid == o.guid);
    }
    // "Button 5", "Key F"
    QString buttonText() const;
    // "Logitech G923 Racing Wheel, button 5"
    QString fullText() const;

    QString serialize() const;
    static InputBinding parse(const QString &text);
};

// Listens to every button on every device in the background: SDL3 joystick events (with
// background events allowed, so it works while AC has focus) and Raw Input with RIDEV_INPUTSINK
// for keyboards. Nothing is polled; both deliver events.
class InputBinder : public QObject
{
    Q_OBJECT

public:
    explicit InputBinder(QObject *parent = nullptr);
    ~InputBinder() override;

    void start();
    void stop();

    void setBinding(const InputBinding &b) { m_binding = b; }
    InputBinding binding() const { return m_binding; }

    // While capturing, the next button pressed on any device is offered as the new binding.
    void beginCapture();
    void endCapture();
    bool isCapturing() const { return m_capturing; }

    // While disabled (race engineer off) the bound button does nothing.
    void setEnabled(bool on) { m_enabled = on; }

    // Whether joysticks can be read (SDL3 was built in).
    static bool hasJoystickSupport();

signals:
    void captured(const QString &serializedBinding, const QString &text);
    void pressed();
    void released();

private:
    void onButton(const InputBinding &b, bool down);
    void sdlLoop();
    void rawLoop();

    InputBinding m_binding;
    bool m_capturing = false;
    bool m_enabled = true;
    bool m_down = false;
    std::atomic<bool> m_running{false};
    std::thread m_sdl;
    std::thread m_raw;
    std::atomic<void *> m_rawWindow{nullptr};
};

} // namespace genxrace
