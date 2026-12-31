#include "ui.h"

#include <QApplication>
#include <QCursor>
#include <QEvent>
#include <QMainWindow>
#include <QMenu>
#include <QPointer>
#include <QTextEdit>
#include <QTextFrame>
#include <QThread>
#include <QTimer>
#include <QWindow>

#include <atomic>
#include <cmath>
#include <cstring>
#include <typeinfo>

static bool is_host_message(const QWidget* window)
{
    if (!window->inherits("QDialog")) return false;
    // TeamSpeak's dialog may inherit QDialog's meta-object without declaring its own.
    const char* type = typeid(*window).name();
    return window->inherits("HostMessageDialog") || !std::strcmp(type, "17HostMessageDialog") ||
           !std::strcmp(type, "class HostMessageDialog");
}

class ActivityTimer final : public QTimer {
public:
    ActivityTimer(void (*activity)(void), int (*auto_close_host_message)(void))
        : activity(activity), autoCloseHostMessage(auto_close_host_message)
    {
        focusTimer.setSingleShot(true);
        connect(&focusTimer, &QTimer::timeout, this, &ActivityTimer::restoreFocus);
    }

    ~ActivityTimer() override
    {
        restoreFocus();
        for (const auto& binding : menus) {
            if (binding.action && binding.action->menu() == binding.controls) {
                binding.action->setMenu(binding.original);
            }
            delete binding.controls.data();
        }
    }

    void hookControls(uint64_t (*current_server)(void), void (*populate)(uint64_t, void*),
                      void (*select)(uint64_t, int))
    {
        currentServer = current_server;
        populateControls = populate;
        selectControl = select;
    }

    void keepReconnectInBackground()
    {
        if (QApplication::applicationState() == Qt::ApplicationActive) return;
        for (auto* widget : QApplication::topLevelWidgets()) {
            if (qobject_cast<QMainWindow*>(widget)) suppressFocus(widget->windowHandle());
        }
        focusTimer.start(1500);
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (!event->spontaneous() && event->type() == QEvent::Show) {
            auto* widget = qobject_cast<QWidget*>(watched);
            if (auto* menu = qobject_cast<QMenu*>(widget)) attachControls(menu);
            if (widget && widget->isWindow()) {
                if (focusTimer.isActive() && qobject_cast<QMainWindow*>(widget)) {
                    suppressFocus(widget->windowHandle());
                } else if (QApplication::applicationState() != Qt::ApplicationActive &&
                           is_host_message(widget) && autoCloseHostMessage()) {
                    // A modal X11 dialog can request focus as soon as it is mapped.
                    widget->setAttribute(Qt::WA_DontShowOnScreen);
                    QTimer::singleShot(0, this, [dialog = QPointer<QWidget>(widget)] {
                        if (!dialog) return;
                        dialog->close();
                        if (dialog) dialog->setAttribute(Qt::WA_DontShowOnScreen, false);
                    });
                }
            }
        }

        switch (event->type()) {
            case QEvent::MouseButtonPress:
                if (focusTimer.isActive() && event->spontaneous()) {
                    auto* window = qobject_cast<QWindow*>(watched);
                    bool suppressed = window && guardedWindows.contains(QPointer<QWindow>(window));
                    restoreFocus();
                    if (suppressed) window->requestActivate();
                }
                activity();
                break;
            case QEvent::KeyPress:
            case QEvent::MouseMove:
            case QEvent::Wheel:
            case QEvent::TouchBegin:
                activity();
                break;
            default:
                break;
        }
        return false;
    }

private:
    struct MenuBinding {
        QPointer<QAction> action;
        QPointer<QMenu> original;
        QPointer<QMenu> controls;
    };

    void attachControls(QMenu* parent)
    {
        if (!currentServer) return;
        // TeamSpeak normally creates the submenu's entries as the Plugins menu opens.
        for (auto entry = menus.begin(); entry != menus.end();) {
            if (entry->action && entry->controls) {
                ++entry;
            } else {
                delete entry->controls.data();
                entry = menus.erase(entry);
            }
        }
        for (auto* action : parent->actions()) {
            QMenu* original = action->menu();
            if (!original || action->text().remove(QLatin1Char('&')) != QStringLiteral("TSGuard")) continue;
            const auto actions = original->actions();
            if (actions.size() != 1 || actions.first()->text() != QStringLiteral("Controls")) continue;

            // The SDK owns the original submenu. Put our live controls under the same action.
            auto* menu = new QMenu(parent);
            menus.append(MenuBinding{action, original, menu});
            action->setMenu(menu);
            connect(menu, &QMenu::aboutToShow, this, [this, menu] {
                menu->clear();
                menuServer = currentServer();
                populateControls(menuServer, menu);
            });
            connect(menu, &QMenu::triggered, this, [this](QAction* selected) {
                selectControl(menuServer, selected->data().toInt());
            });
        }
    }

    void suppressFocus(QWindow* window)
    {
        if (!window || window->flags().testFlag(Qt::WindowDoesNotAcceptFocus)) return;
        guardedWindows.append(window);
        window->setFlag(Qt::WindowDoesNotAcceptFocus);
    }

    void restoreFocus()
    {
        focusTimer.stop();
        for (const auto& window : guardedWindows) {
            if (window) window->setFlag(Qt::WindowDoesNotAcceptFocus, false);
        }
        guardedWindows.clear();
    }

    void (*activity)(void);
    int (*autoCloseHostMessage)(void);
    QTimer focusTimer;
    QList<QPointer<QWindow>> guardedWindows;
    QList<MenuBinding> menus;
    uint64_t (*currentServer)(void) = nullptr;
    void (*populateControls)(uint64_t, void*) = nullptr;
    void (*selectControl)(uint64_t, int) = nullptr;
    uint64_t menuServer = 0;
};

static ActivityTimer* timer;
static QPointer<QMenu> controls;
static std::atomic<uint32_t> chatColor{0};

static double luminance(const QColor& color)
{
    const auto linear = [](double value) {
        return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
}

extern "C" uint32_t tsg_ui_chat_color(void)
{
    // QWidget palettes must be read on the GUI thread.
    if (!qApp || QThread::currentThread() != qApp->thread()) return chatColor.load();

    const QTextEdit* chat = nullptr;
    for (const auto* widget : QApplication::allWidgets()) {
        const auto* text = qobject_cast<const QTextEdit*>(widget);
        if (!text || (text->objectName() != QStringLiteral("ChatTab") && !text->inherits("ChatTab"))) continue;
        chat = text;
        if (text->isVisible()) break;
    }

    const QPalette palette = chat ? chat->viewport()->palette() : QApplication::palette("QTextEdit");
    QColor background = palette.color(QPalette::Base);
    QColor foreground = palette.color(QPalette::Text);
    if (chat) {
        const QBrush documentBackground = chat->document()->rootFrame()->frameFormat().background();
        if (documentBackground.style() == Qt::SolidPattern && documentBackground.color().alpha() == 255) {
            background = documentBackground.color();
        }
    }

    const double base = luminance(background) + 0.05;
    const double text = luminance(foreground) + 0.05;
    if (qMax(base, text) / qMin(base, text) < 4.5) {
        foreground = 1.05 / base > base / 0.05 ? Qt::white : Qt::black;
    }
    const uint32_t rgb = foreground.rgb() & 0xFFFFFFu;
    chatColor.store(rgb);
    return rgb;
}

extern "C" void tsg_ui_start(void (*tick)(void), void (*activity)(void), int (*auto_close_host_message)(void))
{
    if (!qApp || QThread::currentThread() != qApp->thread()) return;
    tsg_ui_chat_color();
    timer = new ActivityTimer(activity, auto_close_host_message);
    qApp->installEventFilter(timer);
    QObject::connect(timer, &QTimer::timeout, timer, tick);
    timer->start(250);
}

extern "C" void tsg_ui_stop(void)
{
    if (timer) qApp->removeEventFilter(timer);
    delete timer;
    timer = nullptr;
    delete controls.data();
}

extern "C" void tsg_ui_hook_controls(uint64_t (*current_server)(void), void (*populate)(uint64_t, void*),
                                      void (*select)(uint64_t, int))
{
    if (timer) timer->hookControls(current_server, populate, select);
}

extern "C" void tsg_ui_keep_reconnect_in_background(void)
{
    if (timer && QThread::currentThread() == timer->thread()) timer->keepReconnectInBackground();
}

extern "C" void tsg_ui_close_host_messages(void)
{
    const auto windows = QApplication::topLevelWidgets();
    for (auto* window : windows) {
        if (window->isVisible() && is_host_message(window)) window->close();
    }
}

extern "C" void tsg_ui_open_menu(uint64_t server, void (*populate)(uint64_t, void*),
                                 void (*select)(uint64_t, int))
{
    delete controls.data();
    auto* menu = new QMenu(QApplication::activeWindow());
    controls = menu;
    populate(server, menu);
    QObject::connect(menu, &QMenu::triggered, menu, [server, select](QAction* action) {
        select(server, action->data().toInt());
    });
    menu->popup(QCursor::pos());
}

extern "C" void tsg_ui_add_action(void* menu, int id, const char* text, int status)
{
    QString label = QString::fromUtf8(text);
    label.replace(QLatin1Char('&'), QStringLiteral("&&"));
    if (status >= 0) {
        label.prepend(status ? QStringLiteral("\u25cf  ") : QStringLiteral("\u25cb  "));
    }
    static_cast<QMenu*>(menu)->addAction(label)->setData(id);
}

extern "C" void tsg_ui_add_separator(void* menu)
{
    static_cast<QMenu*>(menu)->addSeparator();
}
