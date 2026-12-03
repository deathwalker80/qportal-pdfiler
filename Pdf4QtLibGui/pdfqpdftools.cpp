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

#include "pdfqpdftools.h"

#ifdef PDF4QT_HAS_QPDF
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFExc.hh>
#include <qpdf/QPDFWriter.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/Pl_Flate.hh>
#include <qpdf/Buffer.hh>
#include <qpdf/QUtil.hh>
#endif

#include <exception>

namespace pdfviewer
{

bool PDFQpdfTools::isAvailable()
{
#ifdef PDF4QT_HAS_QPDF
    return true;
#else
    return false;
#endif
}

QString PDFQpdfTools::getVersion()
{
#ifdef PDF4QT_HAS_QPDF
    return QString::fromStdString(QPDF::QPDFVersion());
#else
    return QString();
#endif
}

PDFQpdfTools::Result PDFQpdfTools::process(Operation operation, const QByteArray& data, const QString& description)
{
    Result result;

#ifdef PDF4QT_HAS_QPDF
    try
    {
        QPDF pdf;
        pdf.setSuppressWarnings(true);
        pdf.setAttemptRecovery(true);

        const QByteArray descriptionUtf8 = description.toUtf8();
        pdf.processMemoryFile(descriptionUtf8.constData(), data.constData(), size_t(data.size()));

        QPDFWriter writer(pdf);
        writer.setOutputMemory();

        switch (operation)
        {
            case Operation::Repair:
                // All objects are read and written again, the damaged structure is replaced
                writer.setObjectStreamMode(qpdf_o_preserve);
                writer.setCompressStreams(true);
                writer.setDecodeLevel(qpdf_dl_generalized);
                break;

            case Operation::Compress:
                // Resources, which are not used by the pages, are removed, the objects
                // are packed into object streams and the streams are compressed again
                QPDFPageDocumentHelper(pdf).removeUnreferencedResources();
                Pl_Flate::setCompressionLevel(9);
                writer.setObjectStreamMode(qpdf_o_generate);
                writer.setCompressStreams(true);
                writer.setDecodeLevel(qpdf_dl_generalized);
                writer.setRecompressFlate(true);
                break;
        }

        writer.write();

        std::shared_ptr<Buffer> buffer = writer.getBufferSharedPointer();
        if (!buffer)
        {
            result.errorMessage = tr("The file was not written.");
            return result;
        }

        result.data = QByteArray(reinterpret_cast<const char*>(buffer->getBuffer()), qsizetype(buffer->getSize()));

        for (const QPDFExc& warning : pdf.getWarnings())
        {
            result.warnings << QString::fromStdString(warning.getMessageDetail());
        }

        result.success = !result.data.isEmpty();
        if (!result.success)
        {
            result.errorMessage = tr("The file was not written.");
        }
    }
    catch (const QPDFExc& exception)
    {
        if (exception.getErrorCode() == qpdf_e_password)
        {
            result.errorMessage = tr("The file is protected by a password.");
        }
        else
        {
            result.errorMessage = QString::fromStdString(exception.getMessageDetail());
        }
    }
    catch (const std::exception& exception)
    {
        result.errorMessage = QString::fromLocal8Bit(exception.what());
    }
#else
    Q_UNUSED(operation);
    Q_UNUSED(data);
    Q_UNUSED(description);
    result.errorMessage = tr("The application was built without the qpdf library.");
#endif

    return result;
}

}   // namespace pdfviewer
