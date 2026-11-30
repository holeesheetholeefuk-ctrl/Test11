// ConPTY implementation of Konsole::Pty. Same public surface Session.cpp uses.
#ifndef PTY_H
#define PTY_H

#include <QObject>
#include <QProcess>
#include <QSize>
#include <QString>
#include <QStringList>
#include <atomic>
#include <thread>

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
// ConPTY (HPCON, CreatePseudoConsole, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE) is only
// declared by the SDK when NTDDI_VERSION >= Windows 10 1809 (RS5).
#ifndef NTDDI_VERSION
#define NTDDI_VERSION 0x0A000006
#endif
#include <windows.h>

namespace Konsole {

class Pty : public QObject
{
    Q_OBJECT
public:
    explicit Pty(QObject *parent = nullptr);
    ~Pty() override;

    int start(const QString &program, const QStringList &arguments,
              const QStringList &environment, ulong winid, bool addToUtmp);

    void setEmptyPTYProperties() {}
    void setWriteable(bool) {}
    void setFlowControlEnabled(bool on) { _xonXoff = on; }
    bool flowControlEnabled() const { return _xonXoff; }
    void setWindowSize(int lines, int cols);
    QSize windowSize() const { return {_cols, _lines}; }
    void setErase(char e) { _erase = e; }
    char erase() const { return _erase; }
    int foregroundProcessGroup() const { return 0; }
    void closePty() { kill(); }

    void setWorkingDirectory(const QString &dir) { _cwd = dir; }
    QProcess::ProcessState state() const { return _running ? QProcess::Running : QProcess::NotRunning; }
    qint64 processId() const { return _running ? (qint64)_pid : 0; }
    bool waitForFinished(int msecs = 30000);
    QProcess::ExitStatus exitStatus() const { return QProcess::NormalExit; }
    void kill();

public slots:
    void setUtf8Mode(bool) {}
    void lockPty(bool) {}
    void sendData(const char *buffer, int length);

signals:
    void receivedData(const char *buffer, int length);
    void finished(int exitCode, QProcess::ExitStatus exitStatus);

private:
    void joinAndClose();

    HANDLE _in = INVALID_HANDLE_VALUE;   // keyboard input -> child
    HANDLE _out = INVALID_HANDLE_VALUE;  // child output -> emulator
    HANDLE _proc = nullptr;
    std::atomic<HPCON> _pty{nullptr};
    DWORD _pid = 0;
    std::thread _reader, _waiter;
    std::atomic<bool> _running{false};
    int _cols = 0, _lines = 0;
    QString _cwd;
    bool _xonXoff = true;
    char _erase = 0;
};

}

#endif // PTY_H
