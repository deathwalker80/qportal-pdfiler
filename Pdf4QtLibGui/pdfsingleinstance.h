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

#ifndef PDFSINGLEINSTANCE_H
#define PDFSINGLEINSTANCE_H

#include "pdfviewerglobal.h"

#include <QObject>
#include <QString>

#include <functional>

class QLocalServer;
class QLocalSocket;

namespace pdfviewer
{

/// Prevents the application from being started more times with the same content.
/// Each running instance listens on a local server. An instance being started asks
/// the running instances of the same user: if one of them has the same file opened
/// (or the application is started without a file), its window is activated; if one
/// of them has no document, it opens the file. In both cases the instance being
/// started finishes. Another file is opened in a new window.
class PDF4QTLIBGUILIBSHARED_EXPORT PDFSingleInstance : public QObject
{
    Q_OBJECT

public:
    explicit PDFSingleInstance(const QString& applicationKey, QObject* parent);
    virtual ~PDFSingleInstance() override;

    /// Function, which returns the file opened in this instance (empty string, if no document is opened)
    void setCurrentFileFunction(std::function<QString()> function) { m_currentFileFunction = std::move(function); }

    /// Function, which opens the file in this instance
    void setOpenFileFunction(std::function<void(const QString&)> function) { m_openFileFunction = std::move(function); }

    /// Function, which brings the window of this instance to the front
    void setActivateFunction(std::function<void()> function) { m_activateFunction = std::move(function); }

    /// Tries to pass the start of the application to a running instance.
    /// \param fileName File to be opened (empty, if the application is started without a file)
    /// \returns True, if a running instance took over (the caller should finish)
    bool passToRunningInstance(const QString& fileName);

    /// Returns true, if an instance of the application is running (and it answers)
    bool isAnyInstanceRunning() const;

    /// Starts to listen to the requests of the instances started later
    void listen();

    /// Stops to listen (the window of this instance is being closed)
    void close();

    /// Brings the window to the front (helper for the activate function)
    static void activateWindow(QWidget* window);

private:
    static constexpr int MAX_INSTANCES = 16;
    static constexpr int TIMEOUT_MS = 400;

    QString getServerName(int index) const;
    QString sendRequest(int index, const QString& command, const QString& fileName) const;
    QString processRequest(const QString& command, const QString& fileName);
    void onNewConnection();
    void onSocketReadyRead(QLocalSocket* socket);

    static QString getCanonicalFileName(const QString& fileName);

    QString m_applicationKey;
    QLocalServer* m_server = nullptr;
    std::function<QString()> m_currentFileFunction;
    std::function<void(const QString&)> m_openFileFunction;
    std::function<void()> m_activateFunction;
};

/// Guarantees, that the process finishes, when the main window is closed. If the
/// process is still running after the timeout (the event loop did not finish, or
/// the cleanup of the application hangs), the reason is written to the log file
/// in the temporary directory and the process is terminated.
class PDF4QTLIBGUILIBSHARED_EXPORT PDFExitGuard
{
public:
    PDFExitGuard() = delete;

    /// Main window was closed, the process must finish within the timeout
    static void mainWindowClosed();

    /// Event loop of the application has finished
    static void eventLoopFinished();
};

/// Writes the times of the start of the application to the log file
/// qportal-pdfiler-start.log in the temporary directory. The log shows, where
/// the time is spent, when the start of the application is slow.
class PDF4QTLIBGUILIBSHARED_EXPORT PDFStartupLog
{
public:
    PDFStartupLog() = delete;

    /// Appends a line with the current time, the process and the text
    /// \param application Short name of the application
    /// \param text Text of the line
    static void write(const QString& application, const QString& text);
};

}   // namespace pdfviewer

#endif // PDFSINGLEINSTANCE_H
