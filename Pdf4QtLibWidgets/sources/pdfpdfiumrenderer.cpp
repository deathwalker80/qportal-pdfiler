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

#include "pdfpdfiumrenderer.h"
#include "pdfdocument.h"
#include "pdfdocumentwriter.h"
#include "pdfpage.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QSettings>

#ifdef PDF4QT_HAS_PDFIUM
#include <fpdfview.h>
#endif

#include <cmath>

namespace pdf
{

#ifdef PDF4QT_HAS_PDFIUM
using PdfiumInitLibraryWithConfig = decltype(&FPDF_InitLibraryWithConfig);
using PdfiumLoadMemDocument64 = decltype(&FPDF_LoadMemDocument64);
using PdfiumCloseDocument = decltype(&FPDF_CloseDocument);
using PdfiumLoadPage = decltype(&FPDF_LoadPage);
using PdfiumClosePage = decltype(&FPDF_ClosePage);
using PdfiumBitmapCreateEx = decltype(&FPDFBitmap_CreateEx);
using PdfiumBitmapDestroy = decltype(&FPDFBitmap_Destroy);
using PdfiumBitmapFillRect = decltype(&FPDFBitmap_FillRect);
using PdfiumRenderPageBitmapWithMatrix = decltype(&FPDF_RenderPageBitmapWithMatrix);
#endif

PDFPdfiumRenderer* PDFPdfiumRenderer::getInstance()
{
    static PDFPdfiumRenderer renderer;
    return &renderer;
}

PDFPdfiumRenderer::Mode PDFPdfiumRenderer::getMode()
{
    // The mode is read from the settings once, it is asked for each drawn page
    PDFPdfiumRenderer* renderer = getInstance();
    if (!renderer->m_modeLoaded)
    {
        QSettings settings(QSettings::IniFormat, QSettings::UserScope, QCoreApplication::organizationName(), QCoreApplication::applicationName());
        const int mode = settings.value("CompatibleDisplay/mode", int(Mode::Automatic)).toInt();
        renderer->m_mode = (mode >= int(Mode::Automatic) && mode <= int(Mode::Never)) ? Mode(mode) : Mode::Automatic;
        renderer->m_modeLoaded = true;
    }
    return renderer->m_mode;
}

void PDFPdfiumRenderer::setMode(Mode mode)
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QCoreApplication::organizationName(), QCoreApplication::applicationName());
    settings.setValue("CompatibleDisplay/mode", int(mode));

    PDFPdfiumRenderer* renderer = getInstance();
    renderer->m_mode = mode;
    renderer->m_modeLoaded = true;
    renderer->m_cache.clear();
}

bool PDFPdfiumRenderer::isAvailable()
{
    return load();
}

QString PDFPdfiumRenderer::getVersion()
{
#ifdef PDF4QT_HAS_PDFIUM_VERSION
    return QStringLiteral(PDF4QT_HAS_PDFIUM_VERSION);
#else
    return QString();
#endif
}

bool PDFPdfiumRenderer::isPageUsed(const QList<PDFRenderError>& errors)
{
    const Mode mode = getMode();
    if (mode == Mode::Never || !load())
    {
        return false;
    }

    if (mode == Mode::Always)
    {
        return true;
    }

    for (const PDFRenderError& error : errors)
    {
        if (error.type == RenderErrorType::Error || error.type == RenderErrorType::NotImplemented || error.type == RenderErrorType::NotSupported)
        {
            return true;
        }
    }

    return false;
}

bool PDFPdfiumRenderer::load()
{
#ifdef PDF4QT_HAS_PDFIUM
    if (m_loadAttempted)
    {
        return m_loaded;
    }
    m_loadAttempted = true;

    // The library is distributed next to the application (Windows) or in the directory of the libraries
    const QString applicationDirectory = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
#ifdef Q_OS_WIN
        applicationDirectory + QStringLiteral("/pdfium.dll"),
#else
        applicationDirectory + QStringLiteral("/../lib/libpdfium.so"),
        applicationDirectory + QStringLiteral("/libpdfium.so"),
#endif
    };

    for (const QString& candidate : candidates)
    {
        if (!QFile::exists(candidate))
        {
            continue;
        }

        m_library.setFileName(QDir::cleanPath(candidate));
        if (m_library.load())
        {
            break;
        }
    }

    if (!m_library.isLoaded())
    {
        return false;
    }

    PdfiumInitLibraryWithConfig initLibrary = reinterpret_cast<PdfiumInitLibraryWithConfig>(m_library.resolve("FPDF_InitLibraryWithConfig"));
    m_loadMemDocument = reinterpret_cast<void*>(m_library.resolve("FPDF_LoadMemDocument64"));
    m_closeDocument = reinterpret_cast<void*>(m_library.resolve("FPDF_CloseDocument"));
    m_loadPage = reinterpret_cast<void*>(m_library.resolve("FPDF_LoadPage"));
    m_closePage = reinterpret_cast<void*>(m_library.resolve("FPDF_ClosePage"));
    m_bitmapCreate = reinterpret_cast<void*>(m_library.resolve("FPDFBitmap_CreateEx"));
    m_bitmapDestroy = reinterpret_cast<void*>(m_library.resolve("FPDFBitmap_Destroy"));
    m_bitmapFillRect = reinterpret_cast<void*>(m_library.resolve("FPDFBitmap_FillRect"));
    m_renderPage = reinterpret_cast<void*>(m_library.resolve("FPDF_RenderPageBitmapWithMatrix"));

    if (!initLibrary || !m_loadMemDocument || !m_closeDocument || !m_loadPage || !m_closePage ||
        !m_bitmapCreate || !m_bitmapDestroy || !m_bitmapFillRect || !m_renderPage)
    {
        m_library.unload();
        return false;
    }

    FPDF_LIBRARY_CONFIG config = { };
    config.version = 2;
    config.m_pUserFontPaths = nullptr;
    config.m_pIsolate = nullptr;
    config.m_v8EmbedderSlot = 0;
    initLibrary(&config);

    m_loaded = true;
    return true;
#else
    return false;
#endif
}

void PDFPdfiumRenderer::resetDocument()
{
#ifdef PDF4QT_HAS_PDFIUM
    if (m_pdfiumDocument)
    {
        reinterpret_cast<PdfiumCloseDocument>(m_closeDocument)(static_cast<FPDF_DOCUMENT>(m_pdfiumDocument));
    }
#endif

    m_pdfiumDocument = nullptr;
    m_document = nullptr;
    m_documentData.clear();
    m_documentFailed = false;
    m_cache.clear();
}

bool PDFPdfiumRenderer::loadDocument(const PDFDocument* document)
{
#ifdef PDF4QT_HAS_PDFIUM
    if (document == m_document)
    {
        return m_pdfiumDocument != nullptr;
    }

    resetDocument();
    m_document = document;

    // The document (with the changes, which are not saved yet) is written into the memory
    QBuffer buffer(&m_documentData);
    buffer.open(QBuffer::WriteOnly);
    PDFDocumentWriter writer(nullptr);
    if (!writer.write(&buffer, document))
    {
        m_documentFailed = true;
        return false;
    }
    buffer.close();

    m_pdfiumDocument = reinterpret_cast<PdfiumLoadMemDocument64>(m_loadMemDocument)(m_documentData.constData(), size_t(m_documentData.size()), nullptr);
    m_documentFailed = m_pdfiumDocument == nullptr;
    return m_pdfiumDocument != nullptr;
#else
    Q_UNUSED(document);
    return false;
#endif
}

QImage PDFPdfiumRenderer::render(const PDFDocument* document, PDFInteger pageIndex, const QTransform& pagePointToPixel, QSize size, QColor paperColor)
{
#ifdef PDF4QT_HAS_PDFIUM
    if (!document || size.isEmpty() || !load() || !loadDocument(document))
    {
        return QImage();
    }

    const PDFPage* page = document->getCatalog()->getPage(pageIndex);
    if (!page)
    {
        return QImage();
    }

    // Cache - the page moved by scrolling has the same image
    for (const CacheItem& item : m_cache)
    {
        if (item.pageIndex == pageIndex && item.size == size && item.paperColor == paperColor.rgba() &&
            qFuzzyCompare(item.matrix.m11(), pagePointToPixel.m11()) && qFuzzyCompare(item.matrix.m12() + 1.0, pagePointToPixel.m12() + 1.0) &&
            qFuzzyCompare(item.matrix.m21() + 1.0, pagePointToPixel.m21() + 1.0) && qFuzzyCompare(item.matrix.m22(), pagePointToPixel.m22()) &&
            std::abs(item.matrix.dx() - pagePointToPixel.dx()) < 0.75 && std::abs(item.matrix.dy() - pagePointToPixel.dy()) < 0.75)
        {
            return item.image;
        }
    }

    // PDFium applies its display matrix first (the page box, the rotation of the page
    // and the coordinates with the origin at the top left corner), then our matrix.
    const QRectF box = page->getCropBox();
    const double left = box.left();
    const double bottom = box.top();
    const double right = box.right();
    const double top = box.bottom();

    QTransform display;
    switch (page->getPageRotation())
    {
        case PageRotation::None:
            display = QTransform(1.0, 0.0, 0.0, -1.0, -left, top);
            break;

        case PageRotation::Rotate90:
            display = QTransform(0.0, 1.0, 1.0, 0.0, -bottom, -left);
            break;

        case PageRotation::Rotate180:
            display = QTransform(-1.0, 0.0, 0.0, 1.0, right, -bottom);
            break;

        case PageRotation::Rotate270:
            display = QTransform(0.0, -1.0, -1.0, 0.0, top, right);
            break;
    }

    bool invertible = false;
    const QTransform displayToPixel = display.inverted(&invertible) * pagePointToPixel;
    if (!invertible)
    {
        return QImage();
    }

    FPDF_PAGE pdfiumPage = reinterpret_cast<PdfiumLoadPage>(m_loadPage)(static_cast<FPDF_DOCUMENT>(m_pdfiumDocument), int(pageIndex));
    if (!pdfiumPage)
    {
        return QImage();
    }

    QImage image(size, QImage::Format_ARGB32);
    FPDF_BITMAP bitmap = reinterpret_cast<PdfiumBitmapCreateEx>(m_bitmapCreate)(image.width(), image.height(), FPDFBitmap_BGRA, image.bits(), int(image.bytesPerLine()));
    if (!bitmap)
    {
        reinterpret_cast<PdfiumClosePage>(m_closePage)(pdfiumPage);
        return QImage();
    }

    reinterpret_cast<PdfiumBitmapFillRect>(m_bitmapFillRect)(bitmap, 0, 0, image.width(), image.height(), paperColor.rgba());

    FS_MATRIX matrix;
    matrix.a = float(displayToPixel.m11());
    matrix.b = float(displayToPixel.m12());
    matrix.c = float(displayToPixel.m21());
    matrix.d = float(displayToPixel.m22());
    matrix.e = float(displayToPixel.dx());
    matrix.f = float(displayToPixel.dy());

    FS_RECTF clipping;
    clipping.left = 0.0f;
    clipping.top = 0.0f;
    clipping.right = float(image.width());
    clipping.bottom = float(image.height());

    // Annotations and forms are displayed by the application, not by PDFium
    reinterpret_cast<PdfiumRenderPageBitmapWithMatrix>(m_renderPage)(bitmap, pdfiumPage, &matrix, &clipping, 0);

    reinterpret_cast<PdfiumBitmapDestroy>(m_bitmapDestroy)(bitmap);
    reinterpret_cast<PdfiumClosePage>(m_closePage)(pdfiumPage);

    CacheItem item;
    item.pageIndex = pageIndex;
    item.matrix = pagePointToPixel;
    item.size = size;
    item.paperColor = paperColor.rgba();
    item.image = image;
    m_cache.insert(m_cache.begin(), item);
    if (m_cache.size() > 6)
    {
        m_cache.pop_back();
    }

    return image;
#else
    Q_UNUSED(document);
    Q_UNUSED(pageIndex);
    Q_UNUSED(pagePointToPixel);
    Q_UNUSED(size);
    Q_UNUSED(paperColor);
    return QImage();
#endif
}

}   // namespace pdf
