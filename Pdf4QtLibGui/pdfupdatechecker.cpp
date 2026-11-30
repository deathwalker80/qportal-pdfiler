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

#include "pdfupdatechecker.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkProxyFactory>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QSettings>
#include <QUrl>
#include <QWidget>

namespace pdfviewer
{

static const char* UPDATE_RELEASES_API_URL = "https://api.github.com/repos/deathwalker80/qportal-pdfiler/releases?per_page=30";
static const char* UPDATE_RELEASES_PAGE_URL = "https://github.com/deathwalker80/qportal-pdfiler/releases";
static const char* UPDATE_SETTINGS_CHECK_AT_STARTUP = "Updates/checkAtStartup";
static const char* UPDATE_SETTINGS_LAST_CHECK = "Updates/lastCheck";

PDFUpdateChecker::PDFUpdateChecker(QWidget* parentWidget, QObject* parent) :
    QObject(parent),
    m_parentWidget(parentWidget),
    m_networkAccessManager(nullptr),
    m_isCheckRunning(false)
{

}

bool PDFUpdateChecker::isCheckAtStartupEnabled()
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QCoreApplication::organizationName(), QCoreApplication::applicationName());
    return settings.value(UPDATE_SETTINGS_CHECK_AT_STARTUP, true).toBool();
}

void PDFUpdateChecker::setCheckAtStartupEnabled(bool enabled)
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QCoreApplication::organizationName(), QCoreApplication::applicationName());
    settings.setValue(UPDATE_SETTINGS_CHECK_AT_STARTUP, enabled);
}

QString PDFUpdateChecker::getNumericVersion(const QString& version)
{
    QString numericVersion;

    for (const QChar character : version)
    {
        if (character.isDigit() || (character == QChar('.') && !numericVersion.isEmpty()))
        {
            numericVersion += character;
        }
        else if (!numericVersion.isEmpty())
        {
            break;
        }
    }

    while (numericVersion.endsWith(QChar('.')))
    {
        numericVersion.chop(1);
    }

    return numericVersion;
}

int PDFUpdateChecker::compareVersions(const QString& version1, const QString& version2)
{
    const QStringList parts1 = version1.split(QChar('.'), Qt::SkipEmptyParts);
    const QStringList parts2 = version2.split(QChar('.'), Qt::SkipEmptyParts);

    const qsizetype count = qMax(parts1.size(), parts2.size());
    for (qsizetype i = 0; i < count; ++i)
    {
        const int part1 = i < parts1.size() ? parts1[i].toInt() : 0;
        const int part2 = i < parts2.size() ? parts2[i].toInt() : 0;

        if (part1 != part2)
        {
            return part1 < part2 ? -1 : 1;
        }
    }

    return 0;
}

void PDFUpdateChecker::checkAtStartup()
{
    if (!isCheckAtStartupEnabled())
    {
        return;
    }

    // Automatic check is performed at most once a day
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QCoreApplication::organizationName(), QCoreApplication::applicationName());
    const QDateTime lastCheck = settings.value(UPDATE_SETTINGS_LAST_CHECK).toDateTime();
    const QDateTime currentDateTime = QDateTime::currentDateTimeUtc();
    if (lastCheck.isValid() && lastCheck.secsTo(currentDateTime) >= 0 && lastCheck.secsTo(currentDateTime) < 20 * 3600)
    {
        return;
    }

    startCheck(true);
}

void PDFUpdateChecker::checkNow()
{
    startCheck(false);
}

void PDFUpdateChecker::startCheck(bool isSilent)
{
    if (m_isCheckRunning)
    {
        return;
    }

    if (!m_networkAccessManager)
    {
        // Proxy of the system is used (computers in the internal network)
        QNetworkProxyFactory::setUseSystemConfiguration(true);
        m_networkAccessManager = new QNetworkAccessManager(this);
    }

    QNetworkRequest request{QUrl(QString::fromLatin1(UPDATE_RELEASES_API_URL))};
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("User-Agent", "Q-Portal-PDFiler");
    request.setTransferTimeout(10000);

    m_isCheckRunning = true;
    QNetworkReply* reply = m_networkAccessManager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, isSilent]() { onReplyFinished(reply, isSilent); });
}

void PDFUpdateChecker::onReplyFinished(QNetworkReply* reply, bool isSilent)
{
    m_isCheckRunning = false;
    reply->deleteLater();

    const QString currentVersion = getNumericVersion(QCoreApplication::applicationVersion());

    QString newestVersion;
    QString newestVersionName;
    QString newestVersionUrl;
    bool isValid = false;

    if (reply->error() == QNetworkReply::NoError)
    {
        const QJsonDocument document = QJsonDocument::fromJson(reply->readAll());
        if (document.isArray())
        {
            isValid = true;

            const QJsonArray releases = document.array();
            for (const QJsonValue& releaseValue : releases)
            {
                const QJsonObject release = releaseValue.toObject();
                if (release.value("draft").toBool())
                {
                    continue;
                }

                const QString version = getNumericVersion(release.value("tag_name").toString());
                if (version.isEmpty())
                {
                    continue;
                }

                if (newestVersion.isEmpty() || compareVersions(version, newestVersion) > 0)
                {
                    newestVersion = version;
                    newestVersionName = release.value("name").toString();
                    newestVersionUrl = release.value("html_url").toString();
                }
            }
        }
    }

    if (!isValid)
    {
        // Computer is not connected to the internet, or the server does not answer
        if (!isSilent)
        {
            QMessageBox::warning(m_parentWidget, tr("Check for Updates"), tr("The check for updates was not possible. This computer is probably not connected to the internet."));
        }
        return;
    }

    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QCoreApplication::organizationName(), QCoreApplication::applicationName());
    settings.setValue(UPDATE_SETTINGS_LAST_CHECK, QDateTime::currentDateTimeUtc());

    if (newestVersion.isEmpty() || compareVersions(newestVersion, currentVersion) <= 0)
    {
        if (!isSilent)
        {
            QMessageBox::information(m_parentWidget, tr("Check for Updates"), tr("You have the latest version (%1).").arg(QCoreApplication::applicationVersion()));
        }
        return;
    }

    if (newestVersionName.isEmpty())
    {
        newestVersionName = newestVersion;
    }

    // Only the address of the releases of the application is opened
    if (!newestVersionUrl.startsWith(QString::fromLatin1(UPDATE_RELEASES_PAGE_URL)))
    {
        newestVersionUrl = QString::fromLatin1(UPDATE_RELEASES_PAGE_URL);
    }

    QMessageBox messageBox(QMessageBox::Information, tr("Check for Updates"),
                           tr("A new version is available: %1.\nInstalled version: %2.").arg(newestVersionName, QCoreApplication::applicationVersion()),
                           QMessageBox::NoButton, m_parentWidget);
    QPushButton* downloadButton = messageBox.addButton(tr("Open the download page"), QMessageBox::AcceptRole);
    messageBox.addButton(tr("Later"), QMessageBox::RejectRole);
    messageBox.exec();

    if (messageBox.clickedButton() == downloadButton)
    {
        QDesktopServices::openUrl(QUrl(newestVersionUrl));
    }
}

}   // namespace pdfviewer
