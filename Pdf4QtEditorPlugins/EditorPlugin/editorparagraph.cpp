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

#include "editorparagraph.h"
#include "pdfpagecontentelements.h"
#include "pdfpagecontenteditorprocessor.h"
#include "pdfeditedtextmarkup.h"
#include "pdffont.h"

#include <QFont>
#include <QFontMetricsF>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <limits>

namespace pdfplugin
{

/// Metrics of the reference font. The widths of the texts of the page are
/// estimated from them, each element has its own ratio to the reference font.
static const QFontMetricsF& getReferenceFontMetrics()
{
    static const QFontMetricsF fontMetrics = []()
    {
        QFont font("Arial");
        font.setPixelSize(100);
        return QFontMetricsF(font);
    }();
    return fontMetrics;
}

/// Reads the numeric value of the attribute of the code (for example size="12")
static bool getCodeAttribute(const QString& code, const QString& name, double& value)
{
    QRegularExpression expression(QString("\\s%1=\"([^\"]*)\"").arg(name));
    QRegularExpressionMatch match = expression.match(code);
    if (!match.hasMatch())
    {
        return false;
    }

    bool ok = false;
    value = match.captured(1).toDouble(&ok);
    return ok;
}

/// Finds the last code of the given name in the codes, returns empty string, if it is not found
static QString getLastCode(const QString& codes, const QString& name, qsizetype* position = nullptr)
{
    const qsizetype index = codes.lastIndexOf(QString("<%1 ").arg(name));
    if (index == -1)
    {
        return QString();
    }

    const qsizetype end = codes.indexOf(QChar('>'), index);
    if (end == -1)
    {
        return QString();
    }

    if (position)
    {
        *position = index;
    }
    return codes.mid(index, end - index + 1);
}

static QString formatNumber(double value)
{
    QString text = QString::number(value, 'f', 4);
    while (text.contains(QChar('.')) && (text.endsWith(QChar('0')) || text.endsWith(QChar('.'))))
    {
        text.chop(1);
    }
    return text;
}

bool EditorParagraph::createSegment(const pdf::PDFPageContentElement* element, Segment& segment) const
{
    const pdf::PDFPageContentElementEdited* editedElement = element ? element->asElementEdited() : nullptr;
    if (!editedElement)
    {
        return false;
    }

    const pdf::PDFEditedPageContentElementText* textElement = editedElement->getElement()->asText();
    if (!textElement)
    {
        return false;
    }

    std::vector<pdf::PDFEditedTextMarkup::TextLine> lines;
    if (!pdf::PDFEditedTextMarkup::parse(textElement->getItemsAsText(), lines) || lines.size() != 1 || lines.front().text.trimmed().isEmpty())
    {
        return false;
    }

    // Symbols of the private area of the font (icons, arrows) are not a text
    bool hasText = false;
    for (QChar character : lines.front().text)
    {
        if (!character.isSpace() && character.category() != QChar::Other_PrivateUse)
        {
            hasText = true;
            break;
        }
    }

    if (!hasText)
    {
        return false;
    }

    // Only a text, which is not rotated nor mirrored, can be laid out into lines
    const QTransform transform = textElement->getTransform();
    if (transform.type() > QTransform::TxScale || transform.m11() <= 0.0 || transform.m22() <= 0.0)
    {
        return false;
    }

    const pdf::PDFPageContentProcessorState& state = textElement->getState();
    const QString& prefix = lines.front().prefix;

    QPointF origin(state.getTextMatrix().dx(), state.getTextMatrix().dy());
    double scale = std::abs(state.getTextMatrix().m22());

    qsizetype tposIndex = -1;
    qsizetype tmatrixIndex = -1;
    const QString tposCode = getLastCode(prefix, "tpos", &tposIndex);
    const QString tmatrixCode = getLastCode(prefix, "tmatrix", &tmatrixIndex);

    if (!tmatrixCode.isEmpty() && tmatrixIndex > tposIndex)
    {
        double m11 = 0.0;
        double m12 = 0.0;
        double m21 = 0.0;
        double m22 = 0.0;
        double x = 0.0;
        double y = 0.0;
        if (!getCodeAttribute(tmatrixCode, "m11", m11) || !getCodeAttribute(tmatrixCode, "m12", m12) ||
            !getCodeAttribute(tmatrixCode, "m21", m21) || !getCodeAttribute(tmatrixCode, "m22", m22) ||
            !getCodeAttribute(tmatrixCode, "x", x) || !getCodeAttribute(tmatrixCode, "y", y))
        {
            return false;
        }

        if (std::abs(m12) > 1e-6 || std::abs(m21) > 1e-6 || m11 <= 0.0 || m22 <= 0.0)
        {
            return false;
        }

        origin = QPointF(x, y);
        scale = m22;
    }
    else if (!tposCode.isEmpty())
    {
        double x = 0.0;
        double y = 0.0;
        if (!getCodeAttribute(tposCode, "x", x) || !getCodeAttribute(tposCode, "y", y))
        {
            return false;
        }

        origin = QPointF(x, y);
        scale = 1.0;
    }
    else if (state.getTextMatrix().type() > QTransform::TxScale)
    {
        return false;
    }

    double fontSize = state.getTextFontSize();
    const QString fontCode = getLastCode(prefix, "tf");
    if (!fontCode.isEmpty())
    {
        getCodeAttribute(fontCode, "size", fontSize);
    }

    segment.element = element;
    segment.elementId = element->getElementId();
    segment.prefix = prefix;
    segment.text = lines.front().text;
    segment.transform = transform;
    segment.textMatrix = state.getTextMatrix();
    segment.originPage = transform.map(origin);
    segment.boundingBox = element->getBoundingBox();
    segment.size = std::abs(fontSize) * scale * transform.m22();

    if (segment.size <= 0.0 || !segment.boundingBox.isValid())
    {
        return false;
    }

    // Elements with the same font, size and color look the same
    QString fontKey;
    if (!fontCode.isEmpty())
    {
        const qsizetype start = fontCode.indexOf("font=\"");
        const qsizetype end = start != -1 ? fontCode.indexOf(QChar('"'), start + 6) : -1;
        if (start != -1 && end != -1)
        {
            fontKey = fontCode.mid(start + 6, end - start - 6);
        }
    }
    else if (state.getTextFont())
    {
        fontKey = QString::fromLatin1(state.getTextFont()->getFontId());
    }

    QString fillKey = getLastCode(prefix, "fill");
    if (fillKey.isEmpty())
    {
        fillKey = state.getFillColor().name(QColor::HexArgb);
    }

    segment.formatKey = QString("%1|%2|%3").arg(fontKey, QString::number(segment.size, 'f', 2), fillKey);
    return true;
}

bool EditorParagraph::isOnLine(const Segment& segment, double baseline, double size) const
{
    const double maximalSize = qMax(size, segment.size);
    const double minimalSize = qMin(size, segment.size);
    const double offset = std::abs(segment.originPage.y() - baseline);

    if (offset <= 0.3 * maximalSize)
    {
        return true;
    }

    // Superscript or subscript has a smaller font (but not much smaller,
    // a large symbol next to the text is not a part of the line)
    return minimalSize < 0.85 * maximalSize && minimalSize >= 0.45 * maximalSize && offset <= 0.6 * maximalSize;
}

EditorParagraph::Line EditorParagraph::createLine(int segmentIndex, const std::vector<int>& candidates, const std::vector<bool>& used) const
{
    const Segment& seed = m_segments[segmentIndex];

    std::vector<int> onLine;
    for (int candidate : candidates)
    {
        if (candidate == segmentIndex || (!used[candidate] && isOnLine(m_segments[candidate], seed.originPage.y(), seed.size)))
        {
            onLine.push_back(candidate);
        }
    }

    std::sort(onLine.begin(), onLine.end(), [this](int left, int right) { return m_segments[left].originPage.x() < m_segments[right].originPage.x(); });
    const auto seedIterator = std::find(onLine.begin(), onLine.end(), segmentIndex);
    const qsizetype seedPosition = std::distance(onLine.begin(), seedIterator);

    // Only the elements, which follow each other, belong to the line (another column
    // of the page can have the text on the same baseline)
    std::vector<int> lineSegments = { segmentIndex };
    double right = qMax(seed.boundingBox.right(), seed.originPage.x());
    for (qsizetype i = seedPosition + 1; i < qsizetype(onLine.size()); ++i)
    {
        const Segment& segment = m_segments[onLine[i]];
        if (segment.originPage.x() - right > 1.2 * qMax(seed.size, segment.size))
        {
            break;
        }

        lineSegments.push_back(onLine[i]);
        right = qMax(right, segment.boundingBox.right());
    }

    double left = seed.originPage.x();
    for (qsizetype i = seedPosition - 1; i >= 0; --i)
    {
        const Segment& segment = m_segments[onLine[i]];
        if (left - qMax(segment.boundingBox.right(), segment.originPage.x()) > 1.2 * qMax(seed.size, segment.size))
        {
            break;
        }

        lineSegments.insert(lineSegments.begin(), onLine[i]);
        left = segment.originPage.x();
    }

    Line line;
    line.segments = std::move(lineSegments);

    // Baseline of the line is the baseline of the largest text (the longest one, when more have the same size)
    int mainSegment = line.segments.front();
    for (int index : line.segments)
    {
        const Segment& segment = m_segments[index];
        const Segment& mainCandidate = m_segments[mainSegment];
        if (segment.size > mainCandidate.size * 1.05 ||
            (segment.size >= mainCandidate.size * 0.95 && segment.text.trimmed().size() > mainCandidate.text.trimmed().size()))
        {
            mainSegment = index;
        }
    }

    line.baseline = m_segments[mainSegment].originPage.y();
    line.size = m_segments[mainSegment].size;
    line.startX = m_segments[line.segments.front()].originPage.x();
    line.endX = line.startX;
    for (int index : line.segments)
    {
        line.endX = qMax(line.endX, m_segments[index].boundingBox.right());
    }

    return line;
}

/// Checks, that the lines are aligned to the left (the first line can be indented) or centered
static bool checkAlignment(const std::vector<EditorParagraph::Line>& lines, bool& centered)
{
    if (lines.size() < 2)
    {
        centered = false;
        return true;
    }

    const double size = lines.front().size;
    const double startReference = lines[1].startX;
    const double centerReference = (lines.front().startX + lines.front().endX) * 0.5;

    bool isLeft = std::abs(lines.front().startX - startReference) <= 3.0 * size;
    bool isCentered = true;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        const EditorParagraph::Line& line = lines[i];
        if (i > 0 && std::abs(line.startX - startReference) > 0.8 * size)
        {
            isLeft = false;
        }

        if (std::abs((line.startX + line.endX) * 0.5 - centerReference) > 1.2 * size)
        {
            isCentered = false;
        }
    }

    centered = !isLeft && isCentered;
    return isLeft || isCentered;
}

bool EditorParagraph::isListItem(const Line& line) const
{
    const QString text = m_segments[line.segments.front()].text.trimmed();
    if (text.isEmpty())
    {
        return false;
    }

    // Bullets, dashes and asterisks
    constexpr QStringView bullets = u"\u2022\u25CF\u25AA\u25A0\u2013\u2014\u25E6\u2023\u2043-*";
    return bullets.contains(text.front());
}

bool EditorParagraph::build(const pdf::PDFPageContentElement* clickedElement, const std::vector<const pdf::PDFPageContentElement*>& pageElements)
{
    m_segments.clear();
    m_lines.clear();
    m_characters.clear();
    m_plainText.clear();

    int clickedIndex = -1;
    for (const pdf::PDFPageContentElement* element : pageElements)
    {
        Segment segment;
        if (createSegment(element, segment))
        {
            if (element == clickedElement)
            {
                clickedIndex = int(m_segments.size());
            }
            m_segments.push_back(std::move(segment));
        }
    }

    if (clickedIndex == -1)
    {
        return false;
    }

    std::vector<int> candidates(m_segments.size());
    for (size_t i = 0; i < candidates.size(); ++i)
    {
        candidates[i] = int(i);
    }

    std::vector<bool> used(m_segments.size(), false);
    auto markUsed = [&used](const Line& line)
    {
        for (int index : line.segments)
        {
            used[index] = true;
        }
    };

    m_lines.push_back(createLine(clickedIndex, candidates, used));
    markUsed(m_lines.back());

    double pitch = 0.0;

    // Finds the next line below (direction -1) or above (direction +1) the paragraph
    auto findNextLine = [&](int direction) -> bool
    {
        const Line& reference = direction < 0 ? m_lines.back() : m_lines.front();

        double left = std::numeric_limits<double>::max();
        double right = std::numeric_limits<double>::lowest();
        for (const Line& line : m_lines)
        {
            left = qMin(left, line.startX);
            right = qMax(right, line.endX);
        }

        int best = -1;
        double bestDistance = std::numeric_limits<double>::max();
        for (int index : candidates)
        {
            if (used[index])
            {
                continue;
            }

            const Segment& segment = m_segments[index];
            if (std::abs(segment.size - reference.size) > 0.15 * reference.size)
            {
                continue;
            }

            const double distance = (segment.originPage.y() - reference.baseline) * direction;
            if (distance < 0.8 * reference.size || distance > 1.75 * reference.size)
            {
                continue;
            }

            if (pitch > 0.0 && std::abs(distance - pitch) > 0.2 * pitch)
            {
                continue;
            }

            if (segment.originPage.x() < left - 1.5 * reference.size || segment.originPage.x() > right)
            {
                continue;
            }

            if (distance < bestDistance - 0.01 || (std::abs(distance - bestDistance) <= 0.01 && best != -1 && segment.originPage.x() < m_segments[best].originPage.x()))
            {
                best = index;
                bestDistance = distance;
            }
        }

        if (best == -1)
        {
            return false;
        }

        Line line = createLine(best, candidates, used);
        if (std::abs(line.size - reference.size) > 0.15 * reference.size)
        {
            return false;
        }

        // Item of a list starts a new paragraph
        if (isListItem(direction < 0 ? line : reference))
        {
            return false;
        }

        std::vector<Line> lines = m_lines;
        if (direction < 0)
        {
            lines.push_back(line);
        }
        else
        {
            lines.insert(lines.begin(), line);
        }

        bool centered = false;
        if (!checkAlignment(lines, centered))
        {
            return false;
        }

        if (pitch <= 0.0)
        {
            pitch = std::abs(reference.baseline - line.baseline);
        }

        markUsed(line);
        m_lines = std::move(lines);
        return true;
    };

    while (findNextLine(-1))
    {
    }

    while (findNextLine(+1))
    {
    }

    checkAlignment(m_lines, m_centered);

    m_left = std::numeric_limits<double>::max();
    m_right = std::numeric_limits<double>::lowest();
    for (size_t lineIndex = 0; lineIndex < m_lines.size(); ++lineIndex)
    {
        const Line& line = m_lines[lineIndex];
        m_left = qMin(m_left, line.startX);
        m_right = qMax(m_right, line.endX);

        for (int index : line.segments)
        {
            m_segments[index].line = int(lineIndex);
            m_segments[index].rise = m_segments[index].originPage.y() - line.baseline;
        }
    }

    // Justified paragraph: all the lines except the last one end at the right edge
    m_justified = false;
    if (!m_centered && m_lines.size() >= 3)
    {
        const double tolerance = qMax(0.25 * m_lines.front().size, 0.006 * (m_right - m_left));
        m_justified = true;
        for (size_t lineIndex = 0; lineIndex + 1 < m_lines.size() && m_justified; ++lineIndex)
        {
            m_justified = m_lines[lineIndex].endX >= m_right - tolerance;
        }
    }

    // Distance of the lines is the median of the distances of the original lines
    std::vector<double> distances;
    for (size_t i = 1; i < m_lines.size(); ++i)
    {
        distances.push_back(m_lines[i - 1].baseline - m_lines[i].baseline);
    }
    std::sort(distances.begin(), distances.end());
    m_pitch = !distances.empty() ? distances[distances.size() / 2] : 1.2 * m_lines.front().size;

    computeRatios();

    // Text of the paragraph: the lines are joined by a space, a word divided
    // by a hyphen at the end of the line is joined together.
    for (size_t lineIndex = 0; lineIndex < m_lines.size(); ++lineIndex)
    {
        const Line& line = m_lines[lineIndex];
        QString lineText;
        for (int index : line.segments)
        {
            lineText += m_segments[index].text;
        }

        if (lineIndex > 0 && !m_characters.empty())
        {
            while (!m_characters.empty() && m_characters.back().character.isSpace())
            {
                m_characters.pop_back();
            }

            const QString nextText = lineText.trimmed();
            const bool isHyphenated = m_characters.size() >= 2 &&
                                      m_characters.back().character == QChar('-') &&
                                      m_characters[m_characters.size() - 2].character.isLetter() &&
                                      !nextText.isEmpty() && nextText.front().isLower();
            if (isHyphenated)
            {
                m_characters.pop_back();
            }
            else if (!m_characters.empty())
            {
                m_characters.push_back({ QChar(' '), m_characters.back().segment });
            }
        }

        for (int index : line.segments)
        {
            for (QChar character : m_segments[index].text)
            {
                m_characters.push_back({ character.isSpace() ? QChar(' ') : character, index });
            }
        }
    }

    // Spaces are simplified: no space at the start and at the end, single spaces between the words
    std::vector<Character> characters;
    for (const Character& character : m_characters)
    {
        if (character.character == QChar(' ') && (characters.empty() || characters.back().character == QChar(' ')))
        {
            continue;
        }
        characters.push_back(character);
    }
    while (!characters.empty() && characters.back().character == QChar(' '))
    {
        characters.pop_back();
    }
    m_characters = std::move(characters);

    for (const Character& character : m_characters)
    {
        m_plainText += character.character;
    }

    return !m_plainText.isEmpty();
}

void EditorParagraph::computeRatios()
{
    const QFontMetricsF& fontMetrics = getReferenceFontMetrics();

    // Ratio from the distance to the next element of the line (it contains the spaces
    // exactly), or from the width of the text
    for (const Line& line : m_lines)
    {
        for (size_t i = 0; i < line.segments.size(); ++i)
        {
            Segment& segment = m_segments[line.segments[i]];
            segment.ratio = 0.0;

            if (segment.text.trimmed().size() < 2)
            {
                continue;
            }

            if (i + 1 < line.segments.size())
            {
                const double advance = m_segments[line.segments[i + 1]].originPage.x() - segment.originPage.x();
                const double width = fontMetrics.horizontalAdvance(segment.text);
                if (advance > 0.0 && width > 0.0)
                {
                    segment.ratio = advance / width;
                }
            }

            if (segment.ratio <= 0.0)
            {
                const double width = fontMetrics.horizontalAdvance(segment.text.trimmed());
                if (width > 0.0)
                {
                    segment.ratio = segment.boundingBox.width() / width;
                }
            }

            // The ratio must correspond to the size of the font
            const double expectedRatio = segment.size / 100.0;
            if (segment.ratio < 0.5 * expectedRatio || segment.ratio > 2.0 * expectedRatio)
            {
                segment.ratio = 0.0;
            }
        }
    }

    // Short elements use the ratio of an element of the same look, or of the font size
    for (Segment& segment : m_segments)
    {
        if (segment.line == -1 || segment.ratio > 0.0)
        {
            continue;
        }

        for (const Segment& other : m_segments)
        {
            if (other.line != -1 && other.ratio > 0.0 && other.formatKey == segment.formatKey)
            {
                segment.ratio = other.ratio;
                break;
            }
        }

        if (segment.ratio <= 0.0)
        {
            for (const Segment& other : m_segments)
            {
                if (other.line != -1 && other.ratio > 0.0)
                {
                    segment.ratio = other.ratio * segment.size / other.size;
                    break;
                }
            }
        }

        if (segment.ratio <= 0.0)
        {
            segment.ratio = segment.size / 100.0;
        }
    }
}

double EditorParagraph::estimateWidth(int segmentIndex, const QString& text) const
{
    return m_segments[segmentIndex].ratio * getReferenceFontMetrics().horizontalAdvance(text);
}

double EditorParagraph::getOriginalAdvance(int segmentIndex, int nextSegmentIndex) const
{
    const Segment& segment = m_segments[segmentIndex];
    if (segment.line == -1 || segment.line != m_segments[nextSegmentIndex].line)
    {
        return -1.0;
    }

    const std::vector<int>& lineSegments = m_lines[segment.line].segments;
    const auto it = std::find(lineSegments.begin(), lineSegments.end(), segmentIndex);
    if (it == lineSegments.end() || std::next(it) == lineSegments.end() || *std::next(it) != nextSegmentIndex)
    {
        return -1.0;
    }

    return m_segments[nextSegmentIndex].originPage.x() - segment.originPage.x();
}

QRectF EditorParagraph::getBoundingBox() const
{
    QRectF boundingBox;
    for (const Line& line : m_lines)
    {
        for (int index : line.segments)
        {
            boundingBox = boundingBox.isNull() ? m_segments[index].boundingBox : boundingBox.united(m_segments[index].boundingBox);
        }
    }
    return boundingBox;
}

int EditorParagraph::getMainSegment(int segmentIndex) const
{
    const Segment& segment = m_segments[segmentIndex];
    if (std::abs(segment.rise) <= 0.05 * segment.size || segment.line == -1)
    {
        return segmentIndex;
    }

    // Superscript - the text continues with the look of the text before it
    const std::vector<int>& lineSegments = m_lines[segment.line].segments;
    const auto it = std::find(lineSegments.begin(), lineSegments.end(), segmentIndex);
    for (auto previous = it; previous != lineSegments.begin();)
    {
        --previous;
        if (std::abs(m_segments[*previous].rise) <= 0.05 * m_segments[*previous].size)
        {
            return *previous;
        }
    }

    for (int index : lineSegments)
    {
        if (std::abs(m_segments[index].rise) <= 0.05 * m_segments[index].size)
        {
            return index;
        }
    }

    return segmentIndex;
}

std::vector<EditorParagraph::Word> EditorParagraph::getOriginalWords() const
{
    std::vector<Word> words;
    Word word;
    for (const Character& character : m_characters)
    {
        if (character.character == QChar(' '))
        {
            if (!word.text.isEmpty())
            {
                words.push_back(std::move(word));
                word = Word();
            }
            continue;
        }

        word.text += character.character;
        word.segments.push_back(character.segment);
    }

    if (!word.text.isEmpty())
    {
        words.push_back(std::move(word));
    }

    return words;
}

std::vector<EditorParagraph::PlacedLine> EditorParagraph::layout(const QString& text, double widthFactor) const
{
    const std::vector<Word> originalWords = getOriginalWords();

    // Words of the new text, the line breaks typed by the user are kept
    std::vector<Word> words;
    const QStringList textLines = text.split(QChar('\n'));
    for (qsizetype lineIndex = 0; lineIndex < textLines.size(); ++lineIndex)
    {
        const QStringList parts = textLines[lineIndex].split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        for (qsizetype i = 0; i < parts.size(); ++i)
        {
            Word word;
            word.text = parts[i];
            word.lineBreakBefore = lineIndex > 0 && i == 0;
            words.push_back(std::move(word));
        }
    }

    // The words, which were not changed, keep their look (each character keeps
    // its element). The longest common subsequence of the words is used.
    const size_t n = originalWords.size();
    const size_t m = words.size();
    std::vector<int> table((n + 1) * (m + 1), 0);
    auto cell = [&table, m](size_t i, size_t j) -> int& { return table[i * (m + 1) + j]; };
    for (size_t i = n; i-- > 0;)
    {
        for (size_t j = m; j-- > 0;)
        {
            cell(i, j) = originalWords[i].text == words[j].text ? cell(i + 1, j + 1) + 1 : qMax(cell(i + 1, j), cell(i, j + 1));
        }
    }

    for (size_t i = 0, j = 0; i < n && j < m;)
    {
        if (originalWords[i].text == words[j].text)
        {
            words[j].segments = originalWords[i].segments;
            ++i;
            ++j;
        }
        else if (cell(i + 1, j) >= cell(i, j + 1))
        {
            ++i;
        }
        else
        {
            ++j;
        }
    }

    // New words get the look of the word before them
    int previousSegment = -1;
    for (size_t j = 0; j < m; ++j)
    {
        Word& word = words[j];
        if (word.segments.empty())
        {
            int segment = previousSegment;
            for (size_t k = j + 1; segment == -1 && k < m; ++k)
            {
                if (!words[k].segments.empty())
                {
                    segment = getMainSegment(words[k].segments.front());
                }
            }

            if (segment == -1)
            {
                segment = m_lines.front().segments.front();
            }

            word.segments.assign(word.text.size(), segment);
        }

        previousSegment = getMainSegment(word.segments.front());
    }

    const size_t originalLineCount = m_lines.size();
    auto getLineStart = [this, originalLineCount](size_t lineIndex)
    {
        if (lineIndex < originalLineCount)
        {
            return m_lines[lineIndex].startX;
        }
        return m_lines[qMin<size_t>(1, originalLineCount - 1)].startX;
    };

    auto getAvailableWidth = [this, &getLineStart, widthFactor](size_t lineIndex)
    {
        if (isSingleLine())
        {
            return std::numeric_limits<double>::max();
        }

        if (m_centered)
        {
            return (m_right - m_left) * widthFactor;
        }

        return (m_right - getLineStart(lineIndex)) * widthFactor;
    };

    auto estimateCharacters = [this](const std::vector<Character>& characters)
    {
        double width = 0.0;
        size_t i = 0;
        while (i < characters.size())
        {
            size_t j = i;
            QString part;
            while (j < characters.size() && characters[j].segment == characters[i].segment)
            {
                part += characters[j].character;
                ++j;
            }

            width += estimateWidth(characters[i].segment, part);
            i = j;
        }
        return width;
    };

    std::vector<PlacedLine> placedLines;
    auto addLine = [&](const std::vector<Character>& characters, bool wrapped)
    {
        const size_t lineIndex = placedLines.size();

        PlacedLine line;
        line.wrapped = wrapped;
        line.baseline = lineIndex < originalLineCount ? m_lines[lineIndex].baseline : m_lines.back().baseline - double(lineIndex - originalLineCount + 1) * m_pitch;
        line.startX = getLineStart(lineIndex);

        // Groups of the characters of the same element
        std::vector<PlacedSegment> groups;
        for (const Character& character : characters)
        {
            if (groups.empty() || groups.back().source != character.segment)
            {
                groups.push_back({ character.segment, QString() });
            }
            groups.back().text += character.character;
        }

        // Line is unchanged, when it has the same elements with the same texts
        if (lineIndex < originalLineCount && groups.size() == m_lines[lineIndex].segments.size())
        {
            bool unchanged = true;
            for (size_t i = 0; i < groups.size() && unchanged; ++i)
            {
                const int source = m_lines[lineIndex].segments[i];
                unchanged = groups[i].source == source && groups[i].text.trimmed() == m_segments[source].text.trimmed();
            }
            line.unchanged = unchanged;
        }

        // Neighbouring groups with the same look are written by one element
        for (const PlacedSegment& group : groups)
        {
            if (!line.segments.empty())
            {
                const Segment& last = m_segments[line.segments.back().source];
                const Segment& current = m_segments[group.source];
                if (last.formatKey == current.formatKey && std::abs(last.rise - current.rise) <= 0.01)
                {
                    line.segments.back().text += group.text;
                    continue;
                }
            }
            line.segments.push_back(group);
        }

        placedLines.push_back(std::move(line));
    };

    std::vector<Character> current;
    for (const Word& word : words)
    {
        if (word.lineBreakBefore && !current.empty())
        {
            addLine(current, false);
            current.clear();
        }

        std::vector<Character> candidate = current;
        if (!candidate.empty())
        {
            // Space has the look of the text before it, but not of a superscript
            const int previous = candidate.back().segment;
            const int spaceSegment = std::abs(m_segments[previous].rise) <= 0.05 * m_segments[previous].size ? previous : word.segments.front();
            candidate.push_back({ QChar(' '), spaceSegment });
        }

        for (qsizetype i = 0; i < word.text.size(); ++i)
        {
            candidate.push_back({ word.text[i], word.segments[size_t(i)] });
        }

        // The estimate can differ from the real width by a few percent, the real
        // width is checked when the text is written (the lines are made shorter then)
        if (!current.empty() && estimateCharacters(candidate) > getAvailableWidth(placedLines.size()) * 1.02)
        {
            addLine(current, true);
            current.clear();

            candidate.clear();
            for (qsizetype i = 0; i < word.text.size(); ++i)
            {
                candidate.push_back({ word.text[i], word.segments[size_t(i)] });
            }
        }

        current = std::move(candidate);
    }

    if (!current.empty())
    {
        addLine(current, false);
    }

    return placedLines;
}

QString EditorParagraph::createMarkup(const Segment& segment, QPointF pagePosition, const QString& text)
{
    const QPointF position = segment.transform.inverted().map(pagePosition);
    QString prefix = segment.prefix;

    qsizetype tposIndex = -1;
    qsizetype tmatrixIndex = -1;
    const QString tposCode = getLastCode(prefix, "tpos", &tposIndex);
    const QString tmatrixCode = getLastCode(prefix, "tmatrix", &tmatrixIndex);
    const qsizetype index = qMax(tposIndex, tmatrixIndex);

    if (index != -1)
    {
        QString code = index == tmatrixIndex ? tmatrixCode : tposCode;
        const qsizetype codeLength = code.size();
        code.replace(QRegularExpression("\\sx=\"[^\"]*\""), QString(" x=\"%1\"").arg(formatNumber(position.x())));
        code.replace(QRegularExpression("\\sy=\"[^\"]*\""), QString(" y=\"%1\"").arg(formatNumber(position.y())));
        prefix.replace(index, codeLength, code);
    }
    else if (segment.textMatrix.type() <= QTransform::TxTranslate)
    {
        prefix += QString("<tpos x=\"%1\" y=\"%2\"/>").arg(formatNumber(position.x()), formatNumber(position.y()));
    }
    else
    {
        const QTransform& matrix = segment.textMatrix;
        prefix += QString("<tmatrix m11=\"%1\" m12=\"%2\" m21=\"%3\" m22=\"%4\" x=\"%5\" y=\"%6\"/>").arg(formatNumber(matrix.m11()), formatNumber(matrix.m12()), formatNumber(matrix.m21()), formatNumber(matrix.m22()), formatNumber(position.x()), formatNumber(position.y()));
    }

    return prefix + text.toHtmlEscaped();
}

}   // namespace pdfplugin
