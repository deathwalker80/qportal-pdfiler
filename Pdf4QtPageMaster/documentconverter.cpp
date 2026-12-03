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

#include "documentconverter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QUrl>
#include <QMarginsF>

#include <map>
#include <memory>

namespace pdfpagemaster
{

bool DocumentConverter::isConvertible(const QString& suffix)
{
    return getKind(suffix) != Kind::None;
}

QStringList DocumentConverter::getConvertibleSuffixes()
{
    return { "doc", "docx", "docm", "dot", "dotx", "rtf", "odt", "ott", "wps",
             "xls", "xlsx", "xlsm", "xlsb", "xlt", "xltx", "ods", "csv",
             "ppt", "pptx", "pptm", "pps", "ppsx", "pot", "potx", "odp",
             "odg", "vsd", "vsdx", "pub",
             "txt", "log", "md", "htm", "html" };
}

DocumentConverter::Kind DocumentConverter::getKind(const QString& suffix)
{
    static const std::map<QString, Kind> kinds =
    {
        { "txt", Kind::Text }, { "log", Kind::Text }, { "md", Kind::Text }, { "htm", Kind::Text }, { "html", Kind::Text },
        { "doc", Kind::TextDocument }, { "docx", Kind::TextDocument }, { "docm", Kind::TextDocument }, { "dot", Kind::TextDocument },
        { "dotx", Kind::TextDocument }, { "rtf", Kind::TextDocument }, { "odt", Kind::TextDocument }, { "ott", Kind::TextDocument },
        { "wps", Kind::TextDocument },
        { "xls", Kind::Spreadsheet }, { "xlsx", Kind::Spreadsheet }, { "xlsm", Kind::Spreadsheet }, { "xlsb", Kind::Spreadsheet },
        { "xlt", Kind::Spreadsheet }, { "xltx", Kind::Spreadsheet }, { "ods", Kind::Spreadsheet }, { "csv", Kind::Spreadsheet },
        { "ppt", Kind::Presentation }, { "pptx", Kind::Presentation }, { "pptm", Kind::Presentation }, { "pps", Kind::Presentation },
        { "ppsx", Kind::Presentation }, { "pot", Kind::Presentation }, { "potx", Kind::Presentation }, { "odp", Kind::Presentation },
        { "odg", Kind::Drawing }, { "vsd", Kind::Drawing }, { "vsdx", Kind::Drawing }, { "pub", Kind::Drawing }
    };

    auto it = kinds.find(suffix.toLower());
    return it != kinds.cend() ? it->second : Kind::None;
}

QString DocumentConverter::getOutputFileName(const QString& fileName)
{
    // Converted documents are deleted, when the application is closed. Each
    // document has its own directory, so the name of the document is kept.
    static std::unique_ptr<QTemporaryDir> temporaryDirectory;
    static int counter = 0;

    if (!temporaryDirectory)
    {
        temporaryDirectory = std::make_unique<QTemporaryDir>();
    }

    if (!temporaryDirectory->isValid())
    {
        return QString();
    }

    const QString directoryName = QString::number(++counter);
    QDir directory(temporaryDirectory->path());
    if (!directory.mkpath(directoryName))
    {
        return QString();
    }

    return directory.filePath(QString("%1/%2.pdf").arg(directoryName, QFileInfo(fileName).completeBaseName()));
}

QString DocumentConverter::convertToPdf(const QString& fileName, QString* errorMessage)
{
    QStringList errorMessages;
    const QStringList outputFileNames = convertToPdf(QStringList({ fileName }), &errorMessages);
    *errorMessage = errorMessages.value(0);
    return outputFileNames.value(0);
}

QStringList DocumentConverter::convertToPdf(const QStringList& fileNames, QStringList* errorMessages)
{
    const qsizetype count = fileNames.size();
    QStringList outputFileNames;
    QStringList microsoftOfficeErrors;
    QStringList libreOfficeErrors;
    errorMessages->clear();

    for (const QString& fileName : fileNames)
    {
        outputFileNames << getOutputFileName(fileName);
        errorMessages->append(QString());
        microsoftOfficeErrors.append(QString());
        libreOfficeErrors.append(QString());
    }

    auto isConverted = [&outputFileNames](qsizetype i)
    {
        const QFileInfo outputFileInfo(outputFileNames[i]);
        return !outputFileNames[i].isEmpty() && outputFileInfo.exists() && outputFileInfo.size() > 0;
    };

    // Texts are converted by the application
    for (qsizetype i = 0; i < count; ++i)
    {
        const Kind kind = getKind(QFileInfo(fileNames[i]).suffix());
        if (kind == Kind::Text && !outputFileNames[i].isEmpty())
        {
            convertText(fileNames[i], outputFileNames[i], &(*errorMessages)[i]);
        }
    }

#ifdef Q_OS_WIN
    // Microsoft Office: one start of the application for all files of the same kind
    for (Kind kind : { Kind::TextDocument, Kind::Spreadsheet, Kind::Presentation })
    {
        QStringList kindFileNames;
        QStringList kindOutputFileNames;
        std::vector<qsizetype> kindIndices;
        for (qsizetype i = 0; i < count; ++i)
        {
            if (getKind(QFileInfo(fileNames[i]).suffix()) == kind && !outputFileNames[i].isEmpty())
            {
                kindFileNames << fileNames[i];
                kindOutputFileNames << outputFileNames[i];
                kindIndices.push_back(i);
            }
        }

        if (!kindFileNames.isEmpty())
        {
            QString error;
            convertByMicrosoftOffice(kind, kindFileNames, kindOutputFileNames, &error);
            for (qsizetype i : kindIndices)
            {
                if (!isConverted(i))
                {
                    microsoftOfficeErrors[i] = error;
                }
            }
        }
    }
#endif

    // LibreOffice converts the files, which were not converted by Microsoft Office
    QStringList remainingFileNames;
    QStringList remainingOutputFileNames;
    std::vector<qsizetype> remainingIndices;
    for (qsizetype i = 0; i < count; ++i)
    {
        const Kind kind = getKind(QFileInfo(fileNames[i]).suffix());
        if (kind != Kind::None && kind != Kind::Text && !outputFileNames[i].isEmpty() && !isConverted(i))
        {
            remainingFileNames << fileNames[i];
            remainingOutputFileNames << outputFileNames[i];
            remainingIndices.push_back(i);
        }
    }

    if (!remainingFileNames.isEmpty())
    {
        QString error;
        convertByLibreOffice(remainingFileNames, remainingOutputFileNames, &error);
        for (qsizetype i : remainingIndices)
        {
            if (!isConverted(i))
            {
                libreOfficeErrors[i] = error;
            }
        }
    }

    // Results and the error messages
    for (qsizetype i = 0; i < count; ++i)
    {
        const QString displayName = QFileInfo(fileNames[i]).fileName();
        const Kind kind = getKind(QFileInfo(fileNames[i]).suffix());

        if (isConverted(i))
        {
            (*errorMessages)[i].clear();
            continue;
        }

        if (kind == Kind::None || outputFileNames[i].isEmpty())
        {
            (*errorMessages)[i] = tr("File '%1' cannot be converted to PDF.").arg(displayName);
        }
        else if (kind == Kind::Text)
        {
            if ((*errorMessages)[i].isEmpty())
            {
                (*errorMessages)[i] = tr("File '%1' was not converted to PDF (no output was created).").arg(displayName);
            }
        }
        else
        {
            QString message = tr("File '%1' cannot be converted to PDF. The conversion needs Microsoft Office or LibreOffice installed on this computer.").arg(displayName);
            for (const QString& detail : { microsoftOfficeErrors[i], libreOfficeErrors[i] })
            {
                if (!detail.isEmpty())
                {
                    message += QString("\n\n%1").arg(detail);
                }
            }
            (*errorMessages)[i] = message;
        }

        outputFileNames[i].clear();
    }

    return outputFileNames;
}

bool DocumentConverter::convertText(const QString& fileName, const QString& outputFileName, QString* errorMessage)
{
    QFile file(fileName);
    if (!file.open(QFile::ReadOnly))
    {
        *errorMessage = tr("File '%1' cannot be read. %2").arg(QFileInfo(fileName).fileName(), file.errorString());
        return false;
    }

    const QString text = QString::fromUtf8(file.readAll());
    file.close();

    QPdfWriter writer(outputFileName);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(20.0, 20.0, 20.0, 20.0), QPageLayout::Millimeter);
    writer.setResolution(300);
    writer.setTitle(QFileInfo(fileName).completeBaseName());

    QTextDocument document;
    const QString suffix = QFileInfo(fileName).suffix().toLower();
    if (suffix == "htm" || suffix == "html")
    {
        // Images and styles of the web page are loaded from its directory only
        document.setBaseUrl(QUrl::fromLocalFile(QFileInfo(fileName).absolutePath() + "/"));
        document.setHtml(text);
    }
    else if (suffix == "md")
    {
        document.setMarkdown(text);
    }
    else
    {
        QFont font("Courier New");
        font.setStyleHint(QFont::Monospace);
        font.setPointSize(10);
        document.setDefaultFont(font);
        document.setPlainText(text);
    }

    document.print(&writer);
    return true;
}

void DocumentConverter::convertByMicrosoftOffice(Kind kind, const QStringList& fileNames, const QStringList& outputFileNames, QString* errorMessage)
{
    // The office application is driven by its automation interface, it is started once
    // for all the files. The script is passed as a command (not as a file), the file names
    // are passed by the environment (separated by '|', which can't be in a file name on
    // Windows), so no quoting of the file names is needed. A file, which can't be opened,
    // does not stop the conversion of the other files.
    QString script;
    switch (kind)
    {
        case Kind::TextDocument:
            script = "$a = New-Object -ComObject Word.Application; "
                     "try { $a.Visible = $false; $a.DisplayAlerts = 0; "
                     "for ($i = 0; $i -lt $in.Count; $i++) { try { "
                     "$d = $a.Documents.Open($in[$i], $false, $true); "
                     "$d.ExportAsFixedFormat($out[$i], 17); $d.Close($false) "
                     "} catch { Write-Output $_.Exception.Message } } } "
                     "finally { $a.Quit() }";
            break;

        case Kind::Spreadsheet:
            script = "$a = New-Object -ComObject Excel.Application; "
                     "try { $a.Visible = $false; $a.DisplayAlerts = $false; "
                     "for ($i = 0; $i -lt $in.Count; $i++) { try { "
                     "$w = $a.Workbooks.Open($in[$i], 0, $true); "
                     "$w.ExportAsFixedFormat(0, $out[$i]); $w.Close($false) "
                     "} catch { Write-Output $_.Exception.Message } } } "
                     "finally { $a.Quit() }";
            break;

        case Kind::Presentation:
            script = "$a = New-Object -ComObject PowerPoint.Application; "
                     "try { for ($i = 0; $i -lt $in.Count; $i++) { try { "
                     "$p = $a.Presentations.Open($in[$i], -1, 0, 0); "
                     "$p.SaveAs($out[$i], 32); $p.Close() "
                     "} catch { Write-Output $_.Exception.Message } } } "
                     "finally { $a.Quit() }";
            break;

        default:
            return;
    }

    script = "$ErrorActionPreference = 'Stop'; "
             "$in = $env:PDFILER_INPUTS -split '\\|'; $out = $env:PDFILER_OUTPUTS -split '\\|'; " + script;

    QStringList nativeFileNames;
    QStringList nativeOutputFileNames;
    for (const QString& fileName : fileNames)
    {
        nativeFileNames << QDir::toNativeSeparators(fileName);
    }
    for (const QString& outputFileName : outputFileNames)
    {
        nativeOutputFileNames << QDir::toNativeSeparators(outputFileName);
    }

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert("PDFILER_INPUTS", nativeFileNames.join(QChar('|')));
    environment.insert("PDFILER_OUTPUTS", nativeOutputFileNames.join(QChar('|')));

    QProcess process;
    process.setProcessEnvironment(environment);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start("powershell.exe", { "-NoProfile", "-NonInteractive", "-Command", script });

    if (!process.waitForStarted(10000))
    {
        *errorMessage = tr("Microsoft Office: %1").arg(process.errorString());
        return;
    }

    // Each file has 3 minutes at most
    const int timeout = int(qMin<qsizetype>(180000 * fileNames.size(), 1800000));
    if (!process.waitForFinished(timeout))
    {
        process.kill();
        process.waitForFinished(5000);
        *errorMessage = tr("Microsoft Office: the conversion took too long and was stopped.");
        return;
    }

    const QString output = QString::fromLocal8Bit(process.readAll()).trimmed();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0 || !output.isEmpty())
    {
        *errorMessage = tr("Microsoft Office: %1").arg(output);
    }
}

QString DocumentConverter::findLibreOffice()
{
    for (const QString& program : { QString("soffice"), QString("libreoffice") })
    {
        const QString path = QStandardPaths::findExecutable(program);
        if (!path.isEmpty())
        {
            return path;
        }
    }

#ifdef Q_OS_WIN
    for (const char* variable : { "ProgramFiles", "ProgramFiles(x86)", "ProgramW6432" })
    {
        const QString programFiles = qEnvironmentVariable(variable);
        if (!programFiles.isEmpty())
        {
            const QString path = QDir(programFiles).filePath("LibreOffice/program/soffice.exe");
            if (QFileInfo::exists(path))
            {
                return path;
            }
        }
    }
#endif

    return QString();
}

void DocumentConverter::convertByLibreOffice(const QStringList& fileNames, const QStringList& outputFileNames, QString* errorMessage)
{
    const QString program = findLibreOffice();
    if (program.isEmpty())
    {
        *errorMessage = tr("LibreOffice: not installed.");
        return;
    }

    // LibreOffice writes the file <base name of the source>.pdf into the output directory,
    // so the files converted at once must have different base names. Each run converts
    // all files with different base names and the converted files are moved to their place.
    std::vector<qsizetype> remaining;
    for (qsizetype i = 0; i < fileNames.size(); ++i)
    {
        remaining.push_back(i);
    }

    while (!remaining.empty())
    {
        std::vector<qsizetype> batch;
        std::vector<qsizetype> postponed;
        QSet<QString> baseNames;
        for (qsizetype i : remaining)
        {
            const QString baseName = QFileInfo(fileNames[i]).completeBaseName().toLower();
            if (baseNames.contains(baseName))
            {
                postponed.push_back(i);
            }
            else
            {
                baseNames.insert(baseName);
                batch.push_back(i);
            }
        }
        remaining = std::move(postponed);

        // LibreOffice runs with its own profile, so it is not blocked by a running instance of the user
        QTemporaryDir outputDirectory;
        QTemporaryDir profileDirectory;
        if (!outputDirectory.isValid())
        {
            *errorMessage = tr("LibreOffice: the temporary directory cannot be created.");
            return;
        }

        QStringList arguments = { "--headless", "--norestore", "--nolockcheck", "--convert-to", "pdf", "--outdir", outputDirectory.path() };
        if (profileDirectory.isValid())
        {
            arguments.prepend(QString("-env:UserInstallation=%1").arg(QString::fromUtf8(QUrl::fromLocalFile(profileDirectory.path()).toEncoded())));
        }
        for (qsizetype i : batch)
        {
            arguments << fileNames[i];
        }

        QProcess process;
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.start(program, arguments);

        if (!process.waitForStarted(10000))
        {
            *errorMessage = tr("LibreOffice: %1").arg(process.errorString());
            return;
        }

        // Each file has 3 minutes at most
        const int timeout = int(qMin<qsizetype>(180000 * qsizetype(batch.size()), 1800000));
        if (!process.waitForFinished(timeout))
        {
            process.kill();
            process.waitForFinished(5000);
            *errorMessage = tr("LibreOffice: the conversion took too long and was stopped.");
            return;
        }

        const QString output = QString::fromLocal8Bit(process.readAll()).trimmed();
        for (qsizetype i : batch)
        {
            const QString convertedFileName = QDir(outputDirectory.path()).filePath(QFileInfo(fileNames[i]).completeBaseName() + ".pdf");
            if (!QFile::exists(convertedFileName) || !QFile::rename(convertedFileName, outputFileNames[i]))
            {
                if (!QFile::exists(convertedFileName) || !QFile::copy(convertedFileName, outputFileNames[i]))
                {
                    *errorMessage = tr("LibreOffice: %1").arg(output);
                }
            }
        }
    }
}

}   // namespace pdfpagemaster
