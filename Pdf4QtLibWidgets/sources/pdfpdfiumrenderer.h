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

#ifndef PDFPDFIUMRENDERER_H
#define PDFPDFIUMRENDERER_H

#include "pdfwidgetsglobal.h"
#include "pdfglobal.h"
#include "pdfexception.h"

#include <QColor>
#include <QImage>
#include <QLibrary>
#include <QTransform>

#include <vector>

namespace pdf
{
class PDFDocument;
class PDFPage;

/// Compatible display of the pages by the PDFium library (the display engine of
/// Google Chrome, BSD/Apache 2.0). The library is loaded at runtime, if it is
/// distributed with the application. It is used for the pages, which the internal
/// engine displays with errors, or for all pages, when the user turns it on.
/// The functions must be called from the main thread.
class PDF4QTLIBWIDGETSSHARED_EXPORT PDFPdfiumRenderer
{
public:
    enum class Mode
    {
        Automatic = 0,  ///< Pages displayed with errors by the internal engine use PDFium
        Always = 1,     ///< All pages use PDFium
        Never = 2       ///< PDFium is not used
    };

    static PDFPdfiumRenderer* getInstance();

    /// Mode of the compatible display (stored in the settings of the application)
    static Mode getMode();
    static void setMode(Mode mode);

    /// Returns true, if the PDFium library was loaded
    bool isAvailable();

    /// Returns the version of the library (build of Chromium), or an empty string
    QString getVersion();

    /// Returns true, if the page should be displayed by PDFium
    /// \param errors Errors of the page displayed by the internal engine
    bool isPageUsed(const QList<PDFRenderError>& errors);

    /// Forgets the document, it is loaded again when a page is rendered
    void resetDocument();

    /// Renders the page into the image
    /// \param document Document
    /// \param pageIndex Index of the page
    /// \param pagePointToPixel Transformation of the page space to the pixels of the image
    /// \param size Size of the image
    /// \param paperColor Color of the paper
    /// \returns Image of the page, or null image, if the page cannot be rendered
    QImage render(const PDFDocument* document, PDFInteger pageIndex, const QTransform& pagePointToPixel, QSize size, QColor paperColor);

private:
    PDFPdfiumRenderer() = default;

    bool load();
    bool loadDocument(const PDFDocument* document);

    struct CacheItem
    {
        PDFInteger pageIndex = -1;
        QTransform matrix;
        QSize size;
        QRgb paperColor = 0;
        QImage image;
    };

    bool m_modeLoaded = false;
    Mode m_mode = Mode::Automatic;
    bool m_loadAttempted = false;
    bool m_loaded = false;
    QLibrary m_library;

    // Functions of the library
    void* m_loadMemDocument = nullptr;
    void* m_closeDocument = nullptr;
    void* m_loadPage = nullptr;
    void* m_closePage = nullptr;
    void* m_bitmapCreate = nullptr;
    void* m_bitmapDestroy = nullptr;
    void* m_bitmapFillRect = nullptr;
    void* m_renderPage = nullptr;

    const PDFDocument* m_document = nullptr;
    QByteArray m_documentData;
    void* m_pdfiumDocument = nullptr;
    bool m_documentFailed = false;

    std::vector<CacheItem> m_cache;
};

}   // namespace pdf

#endif // PDFPDFIUMRENDERER_H
