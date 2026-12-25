#include "Linux.h"
#include <KDecoration3/Private/DecorationBridge>
#include <KDecoration3/Private/DecorationSettingsPrivate>
#include <KDecoration3/Private/DecoratedWindowPrivate>
#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/DecorationSettings>
#include <KDecoration3/DecorationButton>
#include <KDecoration3/Decoration>
#include <KPluginFactory>
#include <KPluginMetaData>
#include <QApplication>
#include <QSettings>
#include <QStandardPaths>
#include <QPainter>
#include <QHoverEvent>
#include <QMouseEvent>
#include <QIcon>
#include <QPalette>
#include <KColorScheme>
#include <QFileInfo>

namespace gui {
namespace {
using namespace KDecoration3;
using Type = DecorationButtonType;
constexpr std::pair<char, Type> actions[] = {{'M', Type::Menu},     {'X', Type::Close},
                                             {'I', Type::Minimize}, {'A', Type::Maximize},
                                             {'_', Type::Spacer},   {'F', Type::KeepAbove}};
struct Frame {
    int width = 640, height = 480;
    float scale = 1;
    SDL_WindowFlags flags = 0;
    QString title;
    QString path =
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/kwinrc";
};

struct Settings final : DecorationSettingsPrivate {
    QList<Type> left, right;
    Settings(DecorationSettings* parent, const Frame& frame) : DecorationSettingsPrivate(parent) {
        QSettings config(frame.path, QSettings::IniFormat);
        config.beginGroup("org.kde.kdecoration2");
        auto read = [&](const char* key, const char* fallback) {
            QList<Type> result;
            for (auto c : config.value(key, fallback).toString())
                for (auto [code, type] : actions)
                    if (c == QLatin1Char(code))
                        result.append(type);
            return result;
        };
        left = read("ButtonsOnLeft", "M");
        right = read("ButtonsOnRight", "IAX");
        int unit = QFontMetrics(QApplication::font()).height();
        setGridUnit(unit);
        setSmallSpacing(std::max(1, unit / 4));
        setLargeSpacing(unit);
    }
    bool isOnAllDesktopsAvailable() const override { return false; }
    bool isAlphaChannelSupported() const override { return true; }
    bool isCloseOnDoubleClickOnMenu() const override { return false; }
    QList<Type> decorationButtonsLeft() const override { return left; }
    QList<Type> decorationButtonsRight() const override { return right; }
    BorderSize borderSize() const override { return BorderSize::None; }
};

// KDecoration queries window state here. SDL owns input dispatch and actions.
struct Client final : DecoratedWindowPrivate {
    Frame& f;
    Client(DecoratedWindow* w, Decoration* d, Frame& frame)
        : DecoratedWindowPrivate(w, d), f(frame) {}
    bool isActive() const override { return f.flags & SDL_WINDOW_INPUT_FOCUS; }
    QString caption() const override { return f.title; }
    QIcon icon() const override { return QIcon::fromTheme("application-x-executable"); }
    bool isMaximized() const override { return f.flags & SDL_WINDOW_MAXIMIZED; }
    bool isMaximizedHorizontally() const override { return isMaximized(); }
    bool isMaximizedVertically() const override { return isMaximized(); }
    bool isKeepAbove() const override { return f.flags & SDL_WINDOW_ALWAYS_ON_TOP; }
    bool isMaximizeable() const override { return isResizeable(); }
    bool isResizeable() const override { return f.flags & SDL_WINDOW_RESIZABLE; }
    qreal width() const override { return f.width; }
    qreal height() const override { return f.height; }
    QSizeF size() const override { return {width(), height()}; }
    QPalette palette() const override { return QApplication::palette(); }
    QColor color(ColorGroup group, ColorRole role) const override {
        KColorScheme colors(group == ColorGroup::Active ? QPalette::Active : QPalette::Inactive,
                            KColorScheme::Header);
        if (group == ColorGroup::Warning)
            return colors.foreground(KColorScheme::NegativeText).color();
        return role == ColorRole::Foreground ? colors.foreground().color()
                                             : colors.background().color();
    }
    Qt::Edges adjacentScreenEdges() const override { return {}; }
    qreal scale() const override { return f.scale; }
    qreal nextScale() const override { return f.scale; }
    QString windowClass() const override { return QApplication::applicationName(); }
    bool isCloseable() const override { return true; }
    bool isMinimizeable() const override { return true; }
    bool isMoveable() const override { return true; }
    bool isOnAllDesktops() const override { return false; }
    bool isShaded() const override { return false; }
    bool isKeepBelow() const override { return false; }
    bool providesContextHelp() const override { return false; }
    bool isModal() const override { return false; }
    bool isShadeable() const override { return false; }
    bool hasApplicationMenu() const override { return false; }
    bool isApplicationMenuActive() const override { return false; }
    void requestShowToolTip(const QString&) override {}
    void requestHideToolTip() override {}
    void requestClose() override {}
    void requestToggleMaximization(Qt::MouseButtons) override {}
    void requestMinimize() override {}
    void requestContextHelp() override {}
    void requestToggleOnAllDesktops() override {}
    void requestToggleShade() override {}
    void requestToggleKeepAbove() override {}
    void requestToggleKeepBelow() override {}
    void requestShowWindowMenu(const QRect&) override {}
    void showApplicationMenu(int) override {}
    void requestShowApplicationMenu(const QRect&, int) override {}
};

struct Bridge final : DecorationBridge {
    Frame frame;
    std::unique_ptr<DecoratedWindowPrivate> createClient(DecoratedWindow* w,
                                                         Decoration* d) override {
        return std::make_unique<Client>(w, d, frame);
    }
    std::unique_ptr<DecorationSettingsPrivate> settings(DecorationSettings* s) override {
        return std::make_unique<Settings>(s, frame);
    }
};

class PlasmaBar final : public TitleBar {
    std::shared_ptr<QApplication> app_;
    Bridge bridge_;
    std::unique_ptr<Decoration> deco_;
    QDateTime modified_;
    Uint64 refresh_{};
    bool dirty_ = true;
    char hover_ = 0, pressed_ = 0;

  public:
    explicit PlasmaBar(std::shared_ptr<QApplication> app) : app_(std::move(app)) {}
    bool load() {
        auto& f = bridge_.frame;
        QSettings config(f.path, QSettings::IniFormat);
        config.beginGroup("org.kde.kdecoration2");
        const auto id = config.value("library", "org.kde.breeze").toString();
        auto meta = KPluginMetaData::findPluginById("org.kde.kdecoration3", id);
        if (!meta.isValid())
            return false;
        auto factory = KPluginFactory::loadFactory(meta);
        if (!factory)
            return false;
        QVariantMap args{{"bridge", QVariant::fromValue<DecorationBridge*>(&bridge_)},
                         {"style", QVariant::fromValue(Style::Titled)}};
        if (config.contains("theme"))
            args.insert("theme", config.value("theme"));
        std::unique_ptr<Decoration> next(
            factory.plugin->create<Decoration>(&bridge_, QVariantList{args}));
        if (!next)
            return false;
        next->setSettings(std::make_shared<DecorationSettings>(&bridge_));
        next->create();
        if (!next->init())
            return false;
        next->apply(next->nextState());
        deco_ = std::move(next);
        QObject::connect(deco_.get(), &Decoration::damaged, &bridge_, [this] { dirty_ = true; });
        modified_ = QFileInfo(f.path).lastModified();
        dirty_ = true;
        return true;
    }
    void update(SDL_Window* window, int width, float scale, char hover, char pressed) override {
        QApplication::processEvents();
        auto& f = bridge_.frame;
        auto flags = SDL_GetWindowFlags(window) & (SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_MAXIMIZED |
                                                   SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALWAYS_ON_TOP);
        auto title = QString::fromUtf8(SDL_GetWindowTitle(window));
        bool reload = f.scale != scale || f.flags != flags || title != f.title;
        if (SDL_GetTicks() >= refresh_) {
            refresh_ = SDL_GetTicks() + 500;
            reload |= modified_ != QFileInfo(f.path).lastModified();
        }
        int pixelHeight = 0;
        SDL_GetWindowSizeInPixels(window, nullptr, &pixelHeight);
        const int h = qRound(pixelHeight / scale);
        bool resized = f.width != width || f.height != h;
        f.height = h;
        f.width = width;
        f.scale = scale;
        f.flags = flags;
        f.title = title;
        if (reload)
            load();
        if (resized) {
            deco_->window()->widthChanged(width);
            deco_->window()->sizeChanged({qreal(width), qreal(h)});
            dirty_ = true;
        }
        if (!dirty_ && hover_ == hover && pressed_ == pressed)
            return;
        dirty_ = false;
        hover_ = hover;
        pressed_ = pressed;
        deco_->apply(deco_->nextState());
        height = deco_->borderTop();
        buttons.clear();
        for (auto* button : deco_->findChildren<DecorationButton*>()) {
            if (!button->isVisible() || !button->isEnabled())
                continue;
            auto r = button->geometry();
            for (auto [code, type] : actions)
                if (button->type() == type && code != '_') {
                    buttons.push_back(
                        {code, {float(r.x()), float(r.y()), float(r.width()), float(r.height())}});
                    if (button->isHovered() != (hover == code)) {
                        QHoverEvent event(hover == code ? QEvent::HoverEnter : QEvent::HoverLeave,
                                          r.center(), r.center(), QPointF{});
                        QApplication::sendEvent(button, &event);
                    }
                    if (button->isPressed() != (pressed == code)) {
                        QMouseEvent event(
                            pressed == code ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease,
                            r.center(), r.center(), Qt::LeftButton,
                            pressed == code ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
                        QApplication::sendEvent(button, &event);
                    }
                }
        }
        QImage buffer(qRound(width * scale), qRound(height * scale),
                      QImage::Format_ARGB32_Premultiplied);
        buffer.setDevicePixelRatio(scale);
        buffer.fill(Qt::transparent);
        QPainter painter(&buffer);
        deco_->paint(&painter, {0, 0, qreal(width), height});
        painter.end();
        raster(reinterpret_cast<const Uint32*>(buffer.constBits()), buffer.width(), buffer.height(),
               buffer.bytesPerLine() / 4);
    }
};
} // namespace
std::unique_ptr<TitleBar> plasmaBar() {
    static int argc = 1;
    static char name[] = "gui-library";
    static char* argv[] = {name, nullptr};
    static std::weak_ptr<QApplication> owned;
    auto app = owned.lock();
    if (!QCoreApplication::instance()) {
        app = std::make_shared<QApplication>(argc, argv);
        owned = app;
    }
    if (!qobject_cast<QApplication*>(QCoreApplication::instance()))
        return {};
    auto bar = std::make_unique<PlasmaBar>(app);
    if (!bar->load())
        return {};
    return bar;
}
} // namespace gui
