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

#include "pdfeditedtextmarkup.h"

#include <QStringList>

namespace pdf
{

bool PDFEditedTextMarkup::parse(const QString& markup, std::vector<TextLine>& lines)
{
    lines.clear();

    auto unescape = [](QString text)
    {
        text.replace("&lt;", "<");
        text.replace("&gt;", ">");
        text.replace("&quot;", "\"");
        text.replace("&apos;", "'");
        text.replace("&#39;", "'");
        text.replace("&amp;", "&");
        return text;
    };

    // Advance (in thousandths of the font size, negative value moves the text
    // to the right), which is displayed as a space between the words
    constexpr double WORD_SPACE_ADVANCE = -180.0;

    TextLine currentLine;
    QString pendingCodes;
    bool hasText = false;

    qsizetype i = 0;
    const qsizetype count = markup.size();
    while (i < count)
    {
        if (markup[i] == QChar('<'))
        {
            const qsizetype end = markup.indexOf(QChar('>'), i);
            if (end == -1)
            {
                // Invalid code
                return false;
            }

            const QString code = markup.mid(i, end - i + 1);
            i = end + 1;

            if (code.startsWith("<character"))
            {
                // Character without unicode value, it cannot be typed by the user
                return false;
            }

            if (!hasText)
            {
                currentLine.prefix += code;
                currentLine.markup += code;
                continue;
            }

            if (code.startsWith("<space") && pendingCodes.isEmpty())
            {
                currentLine.markup += code;

                const qsizetype valueStart = code.indexOf(QChar('"'));
                const qsizetype valueEnd = code.indexOf(QChar('"'), valueStart + 1);
                if (valueStart != -1 && valueEnd != -1)
                {
                    bool ok = false;
                    const double advance = code.mid(valueStart + 1, valueEnd - valueStart - 1).toDouble(&ok);
                    if (ok && advance <= WORD_SPACE_ADVANCE && !currentLine.text.endsWith(QChar(' ')))
                    {
                        currentLine.text += QChar(' ');
                    }
                }
                continue;
            }

            pendingCodes += code;
        }
        else
        {
            qsizetype end = markup.indexOf(QChar('<'), i);
            if (end == -1)
            {
                end = count;
            }

            const QString rawText = markup.mid(i, end - i);
            const QString text = unescape(rawText);
            i = end;

            if (text.contains(QChar('\n')))
            {
                // Line break is used as the separator of the lines
                return false;
            }

            if (!pendingCodes.isEmpty())
            {
                if (pendingCodes.contains("<tpos") || pendingCodes.contains("<tmatrix"))
                {
                    // Text is positioned - new line
                    lines.push_back(currentLine);
                    currentLine = TextLine();
                    currentLine.prefix = pendingCodes;
                }

                currentLine.markup += pendingCodes;
                pendingCodes.clear();
            }

            currentLine.markup += rawText;
            currentLine.text += text;
            hasText = true;
        }
    }

    currentLine.markup += pendingCodes;
    lines.push_back(currentLine);
    return true;
}

QString PDFEditedTextMarkup::create(const std::vector<TextLine>& lines, const QString& plainText)
{
    if (lines.empty())
    {
        return plainText.toHtmlEscaped();
    }

    QStringList texts = plainText.split(QChar('\n'));

    // Lines, which were added by the user, have no position - they continue on the last line
    while (texts.size() > qsizetype(lines.size()))
    {
        const QString text = texts.takeLast();
        texts.back() += QChar(' ') + text;
    }

    QString markup;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        const TextLine& line = lines[i];
        const QString text = qsizetype(i) < texts.size() ? texts[qsizetype(i)] : QString();

        if (text == line.text)
        {
            // Unchanged line keeps all its formatting codes
            markup += line.markup;
        }
        else
        {
            markup += line.prefix;
            markup += text.toHtmlEscaped();
        }
    }

    return markup;
}

QString PDFEditedTextMarkup::getPlainText(const std::vector<TextLine>& lines)
{
    QStringList texts;
    for (const TextLine& line : lines)
    {
        texts << line.text;
    }
    return texts.join(QChar('\n'));
}

}   // namespace pdf
