#pragma once

#include <QObject>
#include <QVariantMap>

// The system's own "Save as" window, through the desktop portal, so it's whichever file
// manager you've set up there.
class FilePicker : public QObject
{
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr);

    // Asks where to save. The answer comes as one of the signals, with the number returned here.
    Q_INVOKABLE int save(const QString &title, const QString &folder, const QString &name);

signals:
    void picked(int request, const QString &path);
    void cancelled(int request);
    void unavailable(int request); // no portal, or one that can't pick files

private slots:
    void onResponse(uint code, const QVariantMap &results);

private:
    void listen(const QString &path);

    int m_serial = 0;
    bool m_waiting = false;
    QString m_request; // the D-Bus path the answer comes on
};
