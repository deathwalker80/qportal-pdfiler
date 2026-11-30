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

#ifndef PDFEDITEDTEXTMARKUP_H
#define PDFEDITEDTEXTMARKUP_H

#include "pdfwidgetsglobal.h"

#include <QString>

#include <vector>

namespace pdf
{

/// Text of an edited text element is stored with formatting codes (position, font,
/// spacing...). The user edits the plain text of the lines, this class converts
/// the text with the codes to the lines of the plain text and back.
class PDF4QTLIBWIDGETSSHARED_EXPORT PDFEditedTextMarkup
{
public:
    PDFEditedTextMarkup() = delete;

    /// Line of the edited text
    struct TextLine
    {
        QString markup; ///< Original text of the line with all formatting codes
        QString prefix; ///< Formatting codes at the beginning of the line
        QString text;   ///< Plain text of the line
    };

    /// Splits the text with formatting codes into the lines of plain text.
    /// \param markup Text with formatting codes
    /// \param[out] lines Lines of the text
    /// \returns False, if the text cannot be edited as plain text
    static bool parse(const QString& markup, std::vector<TextLine>& lines);

    /// Creates the text with formatting codes from the edited plain text. Lines, which
    /// were not changed, keep their original formatting codes.
    static QString create(const std::vector<TextLine>& lines, const QString& plainText);

    /// Returns the plain text of the lines
    static QString getPlainText(const std::vector<TextLine>& lines);
};

}   // namespace pdf

#endif // PDFEDITEDTEXTMARKUP_H
