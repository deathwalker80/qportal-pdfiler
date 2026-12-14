// MIT License
//
// Copyright (c) 2018-2026 Jakub Melka and Contributors
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#include "pdfsingleinstance.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTextStream>
#include <QTimer>
#include <QWidget>
#include <QWindow>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <thread>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace pdfviewer
{

PDFSingleInstance::PDFSingleInstance(const QString& applicationKey, QObject* parent) :
    QObject(parent),
    m_applicationKey(applicationKey)
{

}

PDFSingleInstance::~PDFSingleInstance()
{
    close();
}

QString PDFSingleInstance::getServerName(int index) const
{
    // Name of the server is unique for the user (more users can work on the same computer)
    const QByteArray userHash = QCryptographicHash::hash(QDir::homePath().toUtf8(), QCryptographicHash::Sha1).toHex().left(12);
    return QString("qportal-pdfiler-%1-%2-%3").arg(m_applicationKey, QString::fromLatin1(userHash)).arg(index);
}

QString PDFSingleInstance::getCanonicalFileName(const QString& fileName)
{
    if (fileName.isEmpty())
    {
        return QString();
    }

    QFileInfo fileInfo(fileName);
    QString canonicalFileName = fileInfo.canonicalFilePath();
    if (canonicalFileName.isEmpty())
    {
        canonicalFileName = fileInfo.absoluteFilePath();
    }

#ifdef Q_OS_WIN
    canonicalFileName = canonicalFileName.toLower();
#endif

    return canonicalFileName;
}

QString PDFSingleInstance::sendRequest(int index, const QString& command, const QString& fileName) const
{
    QLocalSocket socket;
    socket.connectToServer(getServerName(index));
    if (!socket.waitForConnected(TIMEOUT_MS))
    {
        return QString();
    }

    const QByteArray request = QString("%1\t%2\n").arg(command, fileName).toUtf8();
    socket.write(request);
    if (!socket.waitForBytesWritten(TIMEOUT_MS))
    {
        return QString();
    }

    QByteArray reply;
    while (!reply.contains('\n'))
    {
        if (!socket.waitForReadyRead(TIMEOUT_MS))
        {
            return QString();
        }
        reply += socket.readAll();
    }

    socket.disconnectFromServer();
    return QString::fromUtf8(reply).trimmed();
}

bool PDFSingleInstance::passToRunningInstance(const QString& fileName)
{
    const QString canonicalFileName = getCanonicalFileName(fileName);

    int instanceWithSameFile = -1;
    int instanceWithoutDocument = -1;
    int firstInstance = -1;

    for (int i = 0; i < MAX_INSTANCES; ++i)
    {
        const QString reply = sendRequest(i, "QUERY", canonicalFileName);
        if (reply.isEmpty())
        {
            continue;
        }

        if (firstInstance == -1)
        {
            firstInstance = i;
        }

        if (reply == "SAME" && instanceWithSameFile == -1)
        {
            instanceWithSameFile = i;
        }

        if (reply == "EMPTY" && instanceWithoutDocument == -1)
        {
            instanceWithoutDocument = i;
        }
    }

    QString command;
    int instance = -1;

    if (canonicalFileName.isEmpty())
    {
        // Application is started without a file - the window of a running instance is displayed
        instance = instanceWithoutDocument != -1 ? instanceWithoutDocument : firstInstance;
        command = "ACTIVATE";
    }
    else if (instanceWithSameFile != -1)
    {
        instance = instanceWithSameFile;
        command = "ACTIVATE";
    }
    else if (instanceWithoutDocument != -1)
    {
        instance = instanceWithoutDocument;
        command = "OPEN";
    }

    if (instance == -1)
    {
        return false;
    }

#ifdef Q_OS_WIN
    // The running instance is allowed to bring its window to the front
    ::AllowSetForegroundWindow(ASFW_ANY);
#endif

    // The file is opened by its original name (the canonical name is for the comparison only)
    const QString absoluteFileName = !fileName.isEmpty() ? QFileInfo(fileName).absoluteFilePath() : QString();
    return sendRequest(instance, command, absoluteFileName) == "OK";
}

bool PDFSingleInstance::isAnyInstanceRunning() const
{
    for (int i = 0; i < MAX_INSTANCES; ++i)
    {
        if (!sendRequest(i, "QUERY", QString()).isEmpty())
        {
            return true;
        }
    }

    return false;
}

void PDFSingleInstance::listen()
{
    if (m_server)
    {
        return;
    }

    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    connect(m_server, &QLocalServer::newConnection, this, &PDFSingleInstance::onNewConnection);

    for (int i = 0; i < MAX_INSTANCES; ++i)
    {
        const QString serverName = getServerName(i);

        // Is the name used by a running instance?
        QLocalSocket socket;
        socket.connectToServer(serverName);
        if (socket.waitForConnected(TIMEOUT_MS))
        {
            socket.disconnectFromServer();
            continue;
        }

        // Nobody listens, a file of the socket can stay after an instance, which did not finish correctly
        QLocalServer::removeServer(serverName);
        if (m_server->listen(serverName))
        {
            return;
        }
    }
}

void PDFSingleInstance::close()
{
    if (m_server)
    {
        m_server->close();
        delete m_server;
        m_server = nullptr;
    }
}

void PDFSingleInstance::activateWindow(QWidget* window)
{
    if (!window)
    {
        return;
    }

    if (window->isMinimized())
    {
        window->setWindowState((window->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    }

    window->show();
    window->raise();
    window->activateWindow();

#ifdef Q_OS_WIN
    ::SetForegroundWindow(reinterpret_cast<HWND>(window->winId()));
#endif
}

QString PDFSingleInstance::processRequest(const QString& command, const QString& fileName)
{
    if (command == "QUERY")
    {
        const QString currentFileName = m_currentFileFunction ? getCanonicalFileName(m_currentFileFunction()) : QString("*");

        if (currentFileName.isEmpty())
        {
            // A dialog is displayed, the instance cannot open a file now
            return QApplication::activeModalWidget() ? QString("OTHER") : QString("EMPTY");
        }

        return (!fileName.isEmpty() && currentFileName == fileName) ? QString("SAME") : QString("OTHER");
    }

    if (command == "ACTIVATE")
    {
        if (m_activateFunction)
        {
            // The reply is sent first, the request must not wait for the window
            QTimer::singleShot(0, this, [this]() { m_activateFunction(); });
        }
        return QString("OK");
    }

    if (command == "OPEN")
    {
        if (!m_openFileFunction || fileName.isEmpty())
        {
            return QString("ERROR");
        }

        QTimer::singleShot(0, this, [this, fileName]()
        {
            if (m_activateFunction)
            {
                m_activateFunction();
            }
            m_openFileFunction(fileName);
        });
        return QString("OK");
    }

    return QString("ERROR");
}

void PDFSingleInstance::onNewConnection()
{
    while (QLocalSocket* socket = m_server->nextPendingConnection())
    {
        connect(socket, &QLocalSocket::readyRead, this, [this, socket]() { onSocketReadyRead(socket); });
        connect(socket, &QLocalSocket::disconnected, socket, &QLocalSocket::deleteLater);

        if (socket->bytesAvailable() > 0)
        {
            onSocketReadyRead(socket);
        }
    }
}

void PDFSingleInstance::onSocketReadyRead(QLocalSocket* socket)
{
    if (!socket->canReadLine())
    {
        return;
    }

    const QString request = QString::fromUtf8(socket->readLine());
    const qsizetype separatorIndex = request.indexOf(QChar('\t'));
    const QString command = separatorIndex != -1 ? request.left(separatorIndex) : request.trimmed();
    QString fileName = separatorIndex != -1 ? request.mid(separatorIndex + 1) : QString();
    while (fileName.endsWith(QChar('\n')) || fileName.endsWith(QChar('\r')))
    {
        fileName.chop(1);
    }

    socket->write(processRequest(command, fileName).toUtf8() + '\n');
    socket->flush();
}

static std::atomic<int> s_exitGuardState = 0;   // 0 - not started, 1 - main window closed, 2 - event loop finished

void PDFExitGuard::mainWindowClosed()
{
    int expectedState = 0;
    if (!s_exitGuardState.compare_exchange_strong(expectedState, 1))
    {
        return;
    }

    // The event loop is finished explicitly (another window, which is not
    // visible to the user, must not keep the application running)
    QTimer::singleShot(0, qApp, &QCoreApplication::quit);

    const std::wstring logFileName = QDir::toNativeSeparators(QDir(QDir::tempPath()).filePath("qportal-pdfiler-exit.log")).toStdWString();
    const std::string logFileNameLocal = QFile::encodeName(QDir(QDir::tempPath()).filePath("qportal-pdfiler-exit.log")).toStdString();
    const std::string applicationName = QCoreApplication::applicationName().toStdString() + " " + QCoreApplication::applicationVersion().toStdString();

    std::thread guardThread([logFileName, logFileNameLocal, applicationName]()
    {
        constexpr int TIMEOUT_SECONDS = 8;
        std::this_thread::sleep_for(std::chrono::seconds(TIMEOUT_SECONDS));

        // The process is still running. The reason is written without Qt
        // (the application is being destroyed) and the process is terminated.
        const char* reason = s_exitGuardState.load() == 2 ? "cleanup after the event loop did not finish" : "event loop did not finish";

#ifdef Q_OS_WIN
        FILE* file = _wfopen(logFileName.c_str(), L"a");
#else
        Q_UNUSED(logFileName);
        FILE* file = fopen(logFileNameLocal.c_str(), "a");
#endif
        if (file)
        {
            fprintf(file, "%lld %s: process terminated by the exit guard, %s\n", static_cast<long long>(time(nullptr)), applicationName.c_str(), reason);
            fclose(file);
        }

#ifdef Q_OS_WIN
        ::TerminateProcess(::GetCurrentProcess(), 0);
#else
        std::_Exit(0);
#endif
    });
    guardThread.detach();
}

void PDFExitGuard::eventLoopFinished()
{
    int expectedState = 1;
    s_exitGuardState.compare_exchange_strong(expectedState, 2);
}

void PDFStartupLog::write(const QString& application, const QString& text)
{
    constexpr qint64 MAX_LOG_SIZE = 256 * 1024;

    QFile file(QDir(QDir::tempPath()).filePath("qportal-pdfiler-start.log"));
    const QIODevice::OpenMode mode = file.size() > MAX_LOG_SIZE ? (QIODevice::WriteOnly | QIODevice::Truncate) : (QIODevice::WriteOnly | QIODevice::Append);
    if (!file.open(mode | QIODevice::Text))
    {
        return;
    }

    const QString line = QString("%1 [%2 %3] %4\n").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz"), application).arg(QCoreApplication::applicationPid()).arg(text);
    file.write(line.toUtf8());
    file.close();
}

}   // namespace pdfviewer
