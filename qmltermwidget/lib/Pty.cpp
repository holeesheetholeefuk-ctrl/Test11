#include "Pty.h"

#include <QDir>
#include <QMetaObject>
#include <QProcessEnvironment>
#include <QtDebug>
#include <algorithm>
#include <string>
#include <vector>

using namespace Konsole;

static std::wstring quoteArg(const QString &a)
{
    std::wstring s = a.toStdWString();
    if (!s.empty() && s.find_first_of(L" \t\"") == std::wstring::npos) return s;
    std::wstring out = L"\"";
    size_t bs = 0;
    for (wchar_t c : s) {
        if (c == L'\\') { ++bs; continue; }
        if (c == L'"') { out.append(bs * 2 + 1, L'\\'); out += L'"'; }
        else { out.append(bs, L'\\'); out += c; }
        bs = 0;
    }
    out.append(bs * 2, L'\\');
    out += L'"';
    return out;
}

Pty::Pty(QObject *parent) : QObject(parent) {}

Pty::~Pty()
{
    kill();
    joinAndClose();
}

int Pty::start(const QString &program, const QStringList &programArguments,
               const QStringList &environment, ulong, bool)
{
    if (_running) return -1;

    const int cols = _cols > 0 ? _cols : 80;
    const int rows = _lines > 0 ? _lines : 24;

    HANDLE inRead = INVALID_HANDLE_VALUE, outWrite = INVALID_HANDLE_VALUE;
    if (!CreatePipe(&inRead, &_in, nullptr, 0)) return -1;
    if (!CreatePipe(&_out, &outWrite, nullptr, 0)) { CloseHandle(inRead); joinAndClose(); return -1; }

    HPCON pty = nullptr;
    HRESULT hr = CreatePseudoConsole(COORD{(SHORT)cols, (SHORT)rows}, inRead, outWrite, 0, &pty);
    CloseHandle(inRead);
    CloseHandle(outWrite);
    if (FAILED(hr)) {
        qWarning() << "CreatePseudoConsole failed (needs Windows 10 1809+):" << Qt::hex << (quint32)hr;
        joinAndClose();
        return -1;
    }
    _pty = pty;

    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)HeapAlloc(GetProcessHeap(), 0, bytes);
    if (!si.lpAttributeList) { joinAndClose(); return -1; }
    InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &bytes);
    UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
                              pty, sizeof(HPCON), nullptr, nullptr);

    // command line: program + args (first entry of programArguments is the program itself)
    std::wstring cmd = quoteArg(program);
    for (int i = 1; i < programArguments.size(); ++i)
        if (!programArguments[i].isEmpty()) cmd += L" " + quoteArg(programArguments[i]);

    // environment block (sorted, UTF-16)
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    bool hasTerm = false;
    for (const QString &pair : environment) {
        int pos = pair.indexOf(QLatin1Char('='));
        if (pos <= 0) continue;
        const QString k = pair.left(pos);
        env.insert(k, pair.mid(pos + 1));
        if (k == QLatin1String("TERM")) hasTerm = true;
    }
    if (!hasTerm) env.insert(QStringLiteral("TERM"), QStringLiteral("xterm-256color"));
    env.insert(QStringLiteral("COLORTERM"), QStringLiteral("truecolor"));
    QStringList keys = env.keys();
    std::sort(keys.begin(), keys.end(), [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    std::wstring block;
    for (const QString &k : keys) {
        block += (k + QLatin1Char('=') + env.value(k)).toStdWString();
        block.push_back(L'\0');
    }
    block.push_back(L'\0');

    const std::wstring wd = QDir::toNativeSeparators(_cwd).toStdWString();

    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE,
                             EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT,
                             (LPVOID)block.data(), wd.empty() ? nullptr : wd.c_str(),
                             &si.StartupInfo, &pi);
    DeleteProcThreadAttributeList(si.lpAttributeList);
    HeapFree(GetProcessHeap(), 0, si.lpAttributeList);
    if (!ok) {
        qWarning() << "CreateProcess failed for" << program << "error" << GetLastError();
        joinAndClose();
        return -1;
    }

    CloseHandle(pi.hThread);
    _proc = pi.hProcess;
    _pid = pi.dwProcessId;
    _running = true;

    HANDLE out = _out, proc = _proc;
    _reader = std::thread([this, out]() {
        char buf[16384];
        DWORD n = 0;
        while (ReadFile(out, buf, sizeof(buf), &n, nullptr) && n > 0) {
            QByteArray chunk(buf, (int)n);
            QMetaObject::invokeMethod(this, [this, chunk]() {
                emit receivedData(chunk.constData(), chunk.size());
            }, Qt::QueuedConnection);
        }
    });
    _waiter = std::thread([this, proc]() {
        WaitForSingleObject(proc, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(proc, &code);
        // closing the pseudo console flushes remaining output and ends the reader
        HPCON p = _pty.exchange(nullptr);
        if (p) ClosePseudoConsole(p);
        if (_reader.joinable()) _reader.join();
        _running = false;
        QMetaObject::invokeMethod(this, [this, code]() {
            emit finished((int)code, QProcess::NormalExit);
        }, Qt::QueuedConnection);
    });
    return 0;
}

void Pty::setWindowSize(int lines, int cols)
{
    _lines = lines;
    _cols = cols;
    HPCON p = _pty.load();
    if (p && lines > 0 && cols > 0)
        ResizePseudoConsole(p, COORD{(SHORT)cols, (SHORT)lines});
}

void Pty::sendData(const char *buffer, int length)
{
    if (_in == INVALID_HANDLE_VALUE || length <= 0 || !_running) return;
    int done = 0;
    while (done < length) {
        DWORD w = 0;
        if (!WriteFile(_in, buffer + done, (DWORD)(length - done), &w, nullptr) || w == 0) {
            qWarning() << "Pty::sendData - could not write to the terminal process.";
            return;
        }
        done += (int)w;
    }
}

bool Pty::waitForFinished(int msecs)
{
    if (!_proc) return false;
    return WaitForSingleObject(_proc, msecs < 0 ? INFINITE : (DWORD)msecs) == WAIT_OBJECT_0;
}

void Pty::kill()
{
    if (_proc && _running) TerminateProcess(_proc, 1);
}

void Pty::joinAndClose()
{
    if (_waiter.joinable()) _waiter.join();
    if (_reader.joinable()) _reader.join();
    HPCON p = _pty.exchange(nullptr);
    if (p) ClosePseudoConsole(p);
    if (_in != INVALID_HANDLE_VALUE) { CloseHandle(_in); _in = INVALID_HANDLE_VALUE; }
    if (_out != INVALID_HANDLE_VALUE) { CloseHandle(_out); _out = INVALID_HANDLE_VALUE; }
    if (_proc) { CloseHandle(_proc); _proc = nullptr; }
    _running = false;
}
