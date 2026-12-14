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

#ifndef EDITORPARAGRAPH_H
#define EDITORPARAGRAPH_H

#include "pdfglobal.h"

#include <QString>
#include <QPointF>
#include <QRectF>
#include <QTransform>

#include <vector>

namespace pdf
{
class PDFPageContentElement;
}

namespace pdfplugin
{

/// Paragraph of the text of a page. A line of a PDF is usually stored as one
/// or more separate text elements (one element for each change of the font,
/// for example a word in bold or a superscript). The paragraph collects the
/// elements of the consecutive lines, which belong together, so the text
/// can be edited as a whole and laid out again into lines of the original width.
class EditorParagraph
{
public:
    /// Text element of the page (a part of a line)
    struct Segment
    {
        const pdf::PDFPageContentElement* element = nullptr;
        pdf::PDFInteger elementId = -1;
        QString prefix;             ///< Codes before the text (color, font, position)
        QString text;               ///< Plain text of the element
        QTransform transform;       ///< Transformation of the element (user space to page space)
        QTransform textMatrix;      ///< Text matrix of the element, when it has no position code
        QPointF originPage;         ///< Origin of the text (start of the baseline) on the page
        QRectF boundingBox;         ///< Bounding box of the text on the page
        double size = 0.0;          ///< Size of the font on the page
        double ratio = 0.0;         ///< Width on the page for a unit of the reference font metrics
        double rise = 0.0;          ///< Vertical offset of the origin from the baseline of the line
        QString formatKey;          ///< Elements with the same key look the same
        int line = -1;              ///< Index of the original line
    };

    /// Original line of the paragraph
    struct Line
    {
        std::vector<int> segments;  ///< Segments sorted from the left to the right
        double baseline = 0.0;
        double startX = 0.0;
        double endX = 0.0;
        double size = 0.0;
    };

    /// Part of a new line, which is written by one element
    struct PlacedSegment
    {
        int source = -1;            ///< Index of the segment, which gives the formatting
        QString text;
    };

    /// New line of the paragraph
    struct PlacedLine
    {
        double baseline = 0.0;
        double startX = 0.0;
        std::vector<PlacedSegment> segments;
        bool unchanged = false;     ///< Line is the same as the original line (elements are kept)
        bool wrapped = false;       ///< Line was ended by the wrapping (it is not the last line of its block)
    };

    /// Collects the paragraph of the clicked text element. Returns false, if the
    /// element is not a text, which can be edited as a paragraph.
    bool build(const pdf::PDFPageContentElement* clickedElement, const std::vector<const pdf::PDFPageContentElement*>& pageElements);

    QString getPlainText() const { return m_plainText; }
    QRectF getBoundingBox() const;
    const std::vector<Segment>& getSegments() const { return m_segments; }
    const std::vector<Line>& getLines() const { return m_lines; }
    double getLeft() const { return m_left; }
    double getRight() const { return m_right; }
    double getCenter() const { return (m_left + m_right) * 0.5; }
    double getLinePitch() const { return m_pitch; }
    bool isCentered() const { return m_centered; }
    bool isJustified() const { return m_justified; }
    bool isSingleLine() const { return m_lines.size() == 1; }

    /// Estimated width of the text written by the segment, on the page
    double estimateWidth(int segmentIndex, const QString& text) const;

    /// Returns the distance of the origins of the segments, if the second segment
    /// follows the first one on the original line, otherwise returns -1.
    double getOriginalAdvance(int segmentIndex, int nextSegmentIndex) const;

    /// Lays out the new text into the lines. The width of the lines is the
    /// original width multiplied by the factor. Line breaks of the text are kept.
    std::vector<PlacedLine> layout(const QString& text, double widthFactor) const;

    /// Creates the codes of the element, which writes the text at the position on the page
    static QString createMarkup(const Segment& segment, QPointF pagePosition, const QString& text);

private:
    struct Character
    {
        QChar character;
        int segment = -1;
    };

    struct Word
    {
        QString text;
        std::vector<int> segments;  ///< Segment of each character
        bool lineBreakBefore = false;
    };

    bool createSegment(const pdf::PDFPageContentElement* element, Segment& segment) const;
    Line createLine(int segmentIndex, const std::vector<int>& candidates, const std::vector<bool>& used) const;
    void computeRatios();
    std::vector<Word> getOriginalWords() const;
    int getMainSegment(int segmentIndex) const;
    bool isOnLine(const Segment& segment, double baseline, double size) const;
    bool isListItem(const Line& line) const;

    std::vector<Segment> m_segments;
    std::vector<Line> m_lines;
    std::vector<Character> m_characters;
    QString m_plainText;
    double m_left = 0.0;
    double m_right = 0.0;
    double m_pitch = 0.0;
    bool m_centered = false;
    bool m_justified = false;
};

}   // namespace pdfplugin

#endif // EDITORPARAGRAPH_H
