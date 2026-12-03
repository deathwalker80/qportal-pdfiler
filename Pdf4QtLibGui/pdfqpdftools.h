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

#ifndef PDFQPDFTOOLS_H
#define PDFQPDFTOOLS_H

#include "pdf4qtlibgui_export.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QString>
#include <QStringList>

namespace pdfviewer
{

/// Repair and compression of PDF files by the qpdf library (Apache 2.0).
/// The content of the pages is not changed, only the structure of the file.
class PDF4QTLIBGUILIBSHARED_EXPORT PDFQpdfTools
{
    Q_DECLARE_TR_FUNCTIONS(pdfviewer::PDFQpdfTools)

public:
    enum class Operation
    {
        Repair,     ///< Reads a damaged file (the table of the objects is rebuilt) and writes it again
        Compress    ///< Compresses the objects and the streams, removes unused resources
    };

    struct Result
    {
        bool success = false;
        QString errorMessage;
        QStringList warnings;   ///< Problems found and repaired while the file was read
        QByteArray data;        ///< Written file
    };

    /// Returns true, if the application was built with the qpdf library
    static bool isAvailable();

    /// Returns the version of the qpdf library
    static QString getVersion();

    /// Processes the PDF file in the memory
    /// \param operation Operation
    /// \param data Content of the PDF file
    /// \param description Name of the file (used in the messages)
    static Result process(Operation operation, const QByteArray& data, const QString& description);
};

}   // namespace pdfviewer

#endif // PDFQPDFTOOLS_H
