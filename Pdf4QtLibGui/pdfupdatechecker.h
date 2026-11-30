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

#ifndef PDFUPDATECHECKER_H
#define PDFUPDATECHECKER_H

#include "pdfviewerglobal.h"

#include <QObject>
#include <QString>

class QWidget;
class QNetworkAccessManager;
class QNetworkReply;

namespace pdfviewer
{

/// Checks, if a newer version of the application is published in the releases of the
/// repository of the application. The automatic check (at the start of the application,
/// at most once a day) is silent: it reports only a newer version, nothing is displayed
/// if the computer is not connected to the internet. The check requested by the user
/// reports each result.
class PDF4QTLIBGUILIBSHARED_EXPORT PDFUpdateChecker : public QObject
{
    Q_OBJECT

public:
    explicit PDFUpdateChecker(QWidget* parentWidget, QObject* parent);

    /// Automatic check at the start of the application
    void checkAtStartup();

    /// Check requested by the user
    void checkNow();

    static bool isCheckAtStartupEnabled();
    static void setCheckAtStartupEnabled(bool enabled);

    /// Returns the numeric part of the version (for example "1.0.1.4"
    /// for the version "1.0.1.4 Beta" or for the tag "v1.0.1.4-beta")
    static QString getNumericVersion(const QString& version);

    /// Compares two numeric versions, returns negative value, zero or positive
    /// value, if the first version is older, the same, or newer than the second one
    static int compareVersions(const QString& version1, const QString& version2);

private:
    void startCheck(bool isSilent);
    void onReplyFinished(QNetworkReply* reply, bool isSilent);

    QWidget* m_parentWidget;
    QNetworkAccessManager* m_networkAccessManager;
    bool m_isCheckRunning;
};

}   // namespace pdfviewer

#endif // PDFUPDATECHECKER_H
