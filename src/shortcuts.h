#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QVariant>

class Config;
class QKeyEvent;

// Every keyboard shortcut: what it does, its default keys and the ones you picked instead
// (shortcuts/<id> in the settings file). The keys, the menus and the settings all read
// this one list.
class Shortcuts : public QObject
{
    Q_OBJECT

    // id → its first keys as shown to people ("Ctrl+Shift+T"), "" if it has none
    Q_PROPERTY(QVariantMap labels READ labels NOTIFY changed)
    // [{ title, actions: [{ id, name, keys: [{ keys, label }], changed }] }]
    Q_PROPERTY(QVariantList groups READ groups NOTIFY changed)
    // While on, the next keys pressed go to recorded() and do nothing else
    Q_PROPERTY(bool recording MEMBER m_recording NOTIFY recordingChanged)

public:
    // Window: works anywhere in a window. Terminal: only while a terminal has the keyboard.
    enum Scope { Window, Terminal };

    explicit Shortcuts(Config *config, QObject *parent = nullptr);
    static Shortcuts *instance() { return s_instance; }

    // The action these keys belong to, or an empty string
    QString match(const QKeyEvent *e, Scope scope) const;

    QVariantMap labels() const;
    QVariantList groups() const;

    // Makes a window's key presses go through here first
    Q_INVOKABLE void attach(QObject *window);
    // Gives keys to an action, in place of its own `replacing` ones if any, and takes them
    // away from whichever action had them
    Q_INVOKABLE void assign(const QString &id, const QString &keys, const QString &replacing);
    Q_INVOKABLE void remove(const QString &id, const QString &keys);
    Q_INVOKABLE void reset(const QString &id); // back to its defaults
    Q_INVOKABLE void resetAll();
    Q_INVOKABLE bool isForTerminal(const QString &id) const; // its scope is Terminal
    Q_INVOKABLE QString name(const QString &id) const;
    Q_INVOKABLE QString ownerOf(const QString &keys) const; // the action's id, or ""
    // Why these can't be a shortcut, or something to know about them; "" if neither
    Q_INVOKABLE QString problemWith(const QString &keys) const;
    Q_INVOKABLE QString warningAbout(const QString &keys) const;
    Q_INVOKABLE QString label(const QString &keys) const;

signals:
    void changed();
    void recordingChanged();
    void activated(QObject *target, const QString &id);
    void recorded(const QString &keys, const QString &label);
    // Only modifiers so far: "Ctrl+Shift+", or "" once they're let go
    void modifiersHeld(const QString &label, bool pressed);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    struct Action
    {
        QString id, group, name;
        Scope scope;
        QStringList defaults;
        QStringList keys;
    };
    QList<Action> m_actions;
    QHash<int, int> m_byKey; // key and modifiers → index in m_actions
    Config *m_config;
    bool m_recording = false;
    static Shortcuts *s_instance;

    Action *find(const QString &id);
    const Action *find(const QString &id) const;
    void load();
    void store(Action &action);
    void index();
};
