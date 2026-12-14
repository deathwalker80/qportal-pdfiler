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

#include "editorplugin.h"
#include "pdfdrawwidget.h"
#include "pdfutils.h"
#include "pdfpagecontenteditorwidget.h"
#include "pdfwidgetutils.h"
#include "pdfpagecontenteditorstylesettings.h"
#include "pdfdocumentbuilder.h"
#include "pdfcertificatemanagerdialog.h"
#include "pdfdocumentwriter.h"
#include "pdfpagecontenteditorprocessor.h"
#include "pdfpagecontenteditorcontentstreambuilder.h"
#include "pdfstreamfilters.h"
#include "pdfoptimizer.h"

#include <QAction>
#include <QToolButton>
#include <QMainWindow>
#include <QMessageBox>
#include <QFileDialog>
#include <QSettings>
#include <QCoreApplication>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QKeyEvent>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QApplication>
#include <QTextDocument>
#include <QAbstractTextDocumentLayout>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTimer>

#include <set>
#include <cmath>

namespace pdfplugin
{

EditorPlugin::EditorPlugin() :
    pdf::PDFPlugin(nullptr),
    m_actions({ }),
    m_tools({ }),
    m_editorWidget(nullptr),
    m_messageBar(nullptr),
    m_scene(nullptr),
    m_sceneSelectionChangeEnabled(true),
    m_isSaving(false),
    m_isUndoRedoInProgress(false)
{
    m_scene.setIsPageContentDrawSuppressed(true);
}

void EditorPlugin::setWidget(pdf::PDFWidget* widget)
{
    Q_ASSERT(!m_widget);

    BaseClass::setWidget(widget);

    QAction* activateAction = new QAction(QIcon(":/pdfplugins/editorplugin/activate.svg"), tr("&Edit page content"), this);
    QAction* createTextAction = new QAction(QIcon(":/pdfplugins/editorplugin/create-text.svg"), tr("Create &Text Label"), this);
    QAction* createFreehandCurveAction = new QAction(QIcon(":/pdfplugins/editorplugin/create-freehand-curve.svg"), tr("Create &Freehand Curve"), this);
    QAction* createAcceptMarkAction = new QAction(QIcon(":/pdfplugins/editorplugin/create-yes-mark.svg"), tr("Create &Accept Mark"), this);
    QAction* createRejectMarkAction = new QAction(QIcon(":/pdfplugins/editorplugin/create-no-mark.svg"), tr("Create &Reject Mark"), this);
    QAction* createRectangleAction = new QAction(QIcon(":/pdfplugins/editorplugin/create-rectangle.svg"), tr("Create R&ectangle"), this);
    QAction* createRoundedRectangleAction = new QAction(QIcon(":/pdfplugins/editorplugin/create-rounded-rectangle.svg"), tr("&Create Rounded Rectangle"), this);
    QAction* createHorizontalLineAction = new QAction(QIcon(":/pdfplugins/editorplugin/create-horizontal-line.svg"), tr("Create &Horizontal Line"), this);
    QAction* createVerticalLineAction = new QAction(QIcon(":/pdfplugins/editorplugin/create-vertical-line.svg"), tr("Create &Vertical Line"), this);
    QAction* createLineAction = new QAction(QIcon(":/pdfplugins/editorplugin/create-line.svg"), tr("Create L&ine"), this);
    QAction* createDotAction = new QAction(QIcon(":/pdfplugins/editorplugin/create-dot.svg"), tr("Create &Dot"), this);
    QAction* createSvgImageAction = new QAction(QIcon(":/pdfplugins/editorplugin/create-svg-image.svg"), tr("Create &SVG Image"), this);
    QAction* createMultipleElementsAction = new QAction(QIcon(":/pdfplugins/editorplugin/create-multiple.svg"), tr("Create &Multiple Elements"), this);
    QAction* undoAction = new QAction(QIcon(":/resources/undo.svg"), tr("&Undo"), this);
    QAction* redoAction = new QAction(QIcon(":/resources/redo.svg"), tr("&Redo"), this);
    QAction* clearAction = new QAction(QIcon(":/pdfplugins/editorplugin/clear.svg"), tr("Clear A&ll Graphics"), this);

    activateAction->setObjectName("editortool_activateAction");
    createTextAction->setObjectName("editortool_createTextAction");
    createFreehandCurveAction->setObjectName("editortool_createFreehandCurveAction");
    createAcceptMarkAction->setObjectName("editortool_createAcceptMarkAction");
    createRejectMarkAction->setObjectName("editortool_createRejectMarkAction");
    createRectangleAction->setObjectName("editortool_createRectangleAction");
    createRoundedRectangleAction->setObjectName("editortool_createRoundedRectangleAction");
    createHorizontalLineAction->setObjectName("editortool_createHorizontalLineAction");
    createVerticalLineAction->setObjectName("editortool_createVerticalLineAction");
    createLineAction->setObjectName("editortool_createLineAction");
    createDotAction->setObjectName("editortool_createDotAction");
    createSvgImageAction->setObjectName("editortool_createSvgImageAction");
    createMultipleElementsAction->setObjectName("editortool_createMultipleElementsAction");
    undoAction->setObjectName("editortool_undoAction");
    redoAction->setObjectName("editortool_redoAction");
    clearAction->setObjectName("editortool_clearAction");

    activateAction->setCheckable(true);
    createTextAction->setCheckable(true);
    createFreehandCurveAction->setCheckable(true);
    createAcceptMarkAction->setCheckable(true);
    createRejectMarkAction->setCheckable(true);
    createRectangleAction->setCheckable(true);
    createRoundedRectangleAction->setCheckable(true);
    createHorizontalLineAction->setCheckable(true);
    createVerticalLineAction->setCheckable(true);
    createLineAction->setCheckable(true);
    createDotAction->setCheckable(true);
    createSvgImageAction->setCheckable(true);
    createMultipleElementsAction->setCheckable(true);
    createMultipleElementsAction->setToolTip(tr("Create Multiple Elements\n\n"
                                                "The creation tool stays active after an element has been created "
                                                "and the size of the last created element is reused, so a single click "
                                                "creates the next element of the same size. "
                                                "Hold Shift to define a different size."));

    m_actions[Activate] = activateAction;
    m_actions[Text] = createTextAction;
    m_actions[FreehandCurve] = createFreehandCurveAction;
    m_actions[AcceptMark] = createAcceptMarkAction;
    m_actions[RejectMark] = createRejectMarkAction;
    m_actions[Rectangle] = createRectangleAction;
    m_actions[RoundedRectangle] = createRoundedRectangleAction;
    m_actions[HorizontalLine] = createHorizontalLineAction;
    m_actions[VerticalLine] = createVerticalLineAction;
    m_actions[Line] = createLineAction;
    m_actions[Dot] = createDotAction;
    m_actions[SvgImage] = createSvgImageAction;
    m_actions[CreateMultipleElements] = createMultipleElementsAction;
    m_actions[Undo] = undoAction;
    m_actions[Redo] = redoAction;
    m_actions[Clear] = clearAction;

    undoAction->setShortcut(QKeySequence::Undo);
    redoAction->setShortcut(QKeySequence::Redo);

    // Jakub Melka: the tool actions are enabled only when the page content editing
    // is active, so single letter shortcuts do not collide with the rest of the
    // application. While a text label is being edited, the printable characters are
    // consumed by the text editor, so the shortcuts do not interfere with typing.
    activateAction->setShortcut(QKeySequence("Ctrl+Shift+E"));
    createTextAction->setShortcut(QKeySequence("T"));
    createFreehandCurveAction->setShortcut(QKeySequence("F"));
    createAcceptMarkAction->setShortcut(QKeySequence("A"));
    createRejectMarkAction->setShortcut(QKeySequence("X"));
    createRectangleAction->setShortcut(QKeySequence("R"));
    createRoundedRectangleAction->setShortcut(QKeySequence("Shift+R"));
    createHorizontalLineAction->setShortcut(QKeySequence("H"));
    createVerticalLineAction->setShortcut(QKeySequence("V"));
    createLineAction->setShortcut(QKeySequence("L"));
    createDotAction->setShortcut(QKeySequence("D"));
    createSvgImageAction->setShortcut(QKeySequence("I"));
    createMultipleElementsAction->setShortcut(QKeySequence("M"));

    QFile acceptMarkFile(":/pdfplugins/editorplugin/accept-mark.svg");
    QByteArray acceptMarkContent;
    if (acceptMarkFile.open(QFile::ReadOnly))
    {
        acceptMarkContent = acceptMarkFile.readAll();
        acceptMarkFile.close();
    }

    QFile rejectMarkFile(":/pdfplugins/editorplugin/reject-mark.svg");
    QByteArray rejectMarkContent;
    if (rejectMarkFile.open(QFile::ReadOnly))
    {
        rejectMarkContent = rejectMarkFile.readAll();
        rejectMarkFile.close();
    }

    m_tools[TextTool] = new pdf::PDFCreatePCElementTextTool(widget->getDrawWidgetProxy(), &m_scene, createTextAction, this);
    m_tools[FreehandCurveTool] = new pdf::PDFCreatePCElementFreehandCurveTool(widget->getDrawWidgetProxy(), &m_scene, createFreehandCurveAction, this);
    m_tools[AcceptMarkTool] = new pdf::PDFCreatePCElementImageTool(widget->getDrawWidgetProxy(), &m_scene, createAcceptMarkAction, acceptMarkContent, false, this);
    m_tools[RejectMarkTool] = new pdf::PDFCreatePCElementImageTool(widget->getDrawWidgetProxy(), &m_scene, createRejectMarkAction, rejectMarkContent, false, this);
    m_tools[RectangleTool] = new pdf::PDFCreatePCElementRectangleTool(widget->getDrawWidgetProxy(), &m_scene, createRectangleAction, false, this);
    m_tools[RoundedRectangleTool] = new pdf::PDFCreatePCElementRectangleTool(widget->getDrawWidgetProxy(), &m_scene, createRoundedRectangleAction, true, this);
    m_tools[HorizontalLineTool] = new pdf::PDFCreatePCElementLineTool(widget->getDrawWidgetProxy(), &m_scene, createHorizontalLineAction, true, false, this);
    m_tools[VerticalLineTool] = new pdf::PDFCreatePCElementLineTool(widget->getDrawWidgetProxy(), &m_scene, createVerticalLineAction, false, true, this);
    m_tools[LineTool] = new pdf::PDFCreatePCElementLineTool(widget->getDrawWidgetProxy(), &m_scene, createLineAction, false, false, this);
    m_tools[DotTool] = new pdf::PDFCreatePCElementDotTool(widget->getDrawWidgetProxy(), &m_scene, createDotAction, this);
    m_tools[ImageTool] = new pdf::PDFCreatePCElementImageTool(widget->getDrawWidgetProxy(), &m_scene, createSvgImageAction, QByteArray(), true, this);

    pdf::PDFToolManager* toolManager = widget->getToolManager();
    for (pdf::PDFWidgetTool* tool : m_tools)
    {
        toolManager->addTool(tool);
        connect(tool, &pdf::PDFWidgetTool::toolActivityChanged, this, &EditorPlugin::onToolActivityChanged);
    }

    m_widget->addInputInterface(&m_scene);
    m_widget->getDrawWidgetProxy()->registerDrawInterface(&m_scene);
    m_scene.setWidget(m_widget);
    connect(&m_scene, &pdf::PDFPageContentScene::sceneChanged, this, &EditorPlugin::onSceneChanged);
    connect(&m_scene, &pdf::PDFPageContentScene::selectionChanged, this, &EditorPlugin::onSceneSelectionChanged);
    connect(&m_scene, &pdf::PDFPageContentScene::editElementRequest, this, &EditorPlugin::onSceneEditElement);
    connect(clearAction, &QAction::triggered, &m_scene, &pdf::PDFPageContentScene::clear);
    connect(undoAction, &QAction::triggered, this, &EditorPlugin::onUndoTriggered);
    connect(redoAction, &QAction::triggered, this, &EditorPlugin::onRedoTriggered);
    connect(activateAction, &QAction::triggered, this, &EditorPlugin::onSetActive);
    connect(createMultipleElementsAction, &QAction::triggered, this, &EditorPlugin::onCreateMultipleElementsTriggered);
    connect(createMultipleElementsAction, &QAction::triggered, this, &EditorPlugin::writeSettings);
    connect(m_widget->getDrawWidgetProxy(), &pdf::PDFDrawWidgetProxy::drawSpaceChanged, this, &EditorPlugin::onDrawSpaceChanged);
    connect(m_widget, &pdf::PDFWidget::sceneActivityChanged, this, &EditorPlugin::onSceneActivityChanged);

    readSettings();
    updateActions();
}

void EditorPlugin::setDocument(const pdf::PDFModifiedDocument& document)
{
    BaseClass::setDocument(document);

    if (document.hasReset())
    {
        clearUndoRedo();
        setActive(false);
        updateActions();
    }
}

std::vector<QAction*> EditorPlugin::getActions() const
{
    // Jakub Melka: all the actions are offered, so the page content editing and its
    // tools can be found in the menu of the application and not only in the toolbox,
    // which is displayed when the editing is already active. A null action creates
    // a separator both in the menu and in the toolbar of the plugin.
    std::vector<QAction*> result;

    result.push_back(m_actions[Activate]);
    result.push_back(nullptr);

    for (auto actionId : { Text, FreehandCurve, AcceptMark, RejectMark,
                           Rectangle, RoundedRectangle, HorizontalLine,
                           VerticalLine, Line, Dot, SvgImage })
    {
        result.push_back(m_actions[actionId]);
    }

    result.push_back(nullptr);
    result.push_back(m_actions[CreateMultipleElements]);
    result.push_back(nullptr);
    result.push_back(m_actions[Undo]);
    result.push_back(m_actions[Redo]);
    result.push_back(m_actions[Clear]);

    return result;
}

QString EditorPlugin::getPluginMenuName() const
{
    return tr("Ed&itor");
}

pdf::PDFPlugin::PluginMenuLocation EditorPlugin::getPluginMenuLocation() const
{
    return PluginMenuLocation::Edit;
}

std::vector<QAction*> EditorPlugin::getToolbarActions() const
{
    // Jakub Melka: only the activation of the page content editing is placed on the
    // toolbar - the tools would not fit on it. They are offered in the menu of the
    // plugin and in the toolbox, which is displayed while the editing is active.
    std::vector<QAction*> result;

    result.push_back(m_actions[Activate]);

    return result;
}

bool EditorPlugin::updatePageContent(pdf::PDFInteger pageIndex,
                                     const std::vector<const pdf::PDFPageContentElement*>& elements,
                                     pdf::PDFDocumentBuilder* builder)
{
    pdf::PDFColorConvertor convertor;
    const pdf::PDFPage* page = m_document->getCatalog()->getPage(pageIndex);
    const pdf::PDFEditedPageContent& editedPageContent = m_editedPageContent.at(pageIndex);

    QRectF mediaBox = page->getMediaBox();
    QRectF mediaBoxMM = page->getMediaBoxMM();

    pdf::PDFPageContentEditorContentStreamBuilder contentStreamBuilder(m_document);
    contentStreamBuilder.setFontDictionary(editedPageContent.getFontDictionary());
    contentStreamBuilder.setXObjectDictionary(editedPageContent.getXObjectDictionary());
    contentStreamBuilder.setGraphicStateDictionary(editedPageContent.getGraphicStateDictionary());
    contentStreamBuilder.setShadingDictionary(editedPageContent.getShadingDictionary());

    for (const pdf::PDFPageContentElement* element : elements)
    {
        const pdf::PDFPageContentElementEdited* editedElement = element->asElementEdited();
        const pdf::PDFPageContentElementRectangle* elementRectangle = element->asElementRectangle();
        const pdf::PDFPageContentElementLine* elementLine = element->asElementLine();
        const pdf::PDFPageContentElementDot* elementDot = element->asElementDot();
        const pdf::PDFPageContentElementFreehandCurve* elementFreehandCurve = element->asElementFreehandCurve();
        const pdf::PDFPageContentImageElement* elementImage = element->asElementImage();
        const pdf::PDFPageContentElementTextBox* elementTextBox = element->asElementTextBox();

        if (editedElement)
        {
            contentStreamBuilder.writeEditedElement(editedElement->getElement());
        }

        if (elementRectangle)
        {
            QRectF rect = elementRectangle->getRectangle();

            QPainterPath path;
            if (elementRectangle->isRounded())
            {
                qreal radius = qMin(rect.width(), rect.height()) * 0.25;
                path.addRoundedRect(rect, radius, radius, Qt::AbsoluteSize);
            }
            else
            {
                path.addRect(rect);
            }

            const bool stroke = elementRectangle->getPen().style() != Qt::NoPen;
            const bool fill = elementRectangle->getBrush().style() != Qt::NoBrush;
            contentStreamBuilder.writeStyledPath(path, elementRectangle->getPen(), elementRectangle->getBrush(), stroke, fill);
        }

        if (elementLine)
        {
            QLineF line = elementLine->getLine();
            QPainterPath path;
            path.moveTo(line.p1());
            path.lineTo(line.p2());

            contentStreamBuilder.writeStyledPath(path, elementLine->getPen(), elementLine->getBrush(), true, false);
        }

        if (elementDot)
        {
            QPen pen = elementDot->getPen();
            const qreal radius = pen.widthF() * 0.5;

            QPainterPath path;
            path.addEllipse(elementDot->getPoint(), radius, radius);

            contentStreamBuilder.writeStyledPath(path, Qt::NoPen, QBrush(pen.color()), false, true);
        }

        if (elementFreehandCurve)
        {
            QPainterPath path = elementFreehandCurve->getCurve();
            contentStreamBuilder.writeStyledPath(path, elementFreehandCurve->getPen(), elementFreehandCurve->getBrush(), true, false);
        }

        if (elementImage)
        {
            QImage image = elementImage->getImage();
            if (!image.isNull())
            {
                contentStreamBuilder.writeImage(image, elementImage->getRectangle());
            }
            else
            {
                // It is probably an SVG image
                pdf::PDFContentEditorPaintDevice paintDevice(&contentStreamBuilder, mediaBox, mediaBoxMM);
                QPainter painter(&paintDevice);

                QList<pdf::PDFRenderError> errors;
                pdf::PDFTextLayoutGetter textLayoutGetter(nullptr, pageIndex);
                elementImage->drawPage(&painter, &m_scene, pageIndex, nullptr, textLayoutGetter, QTransform(), convertor, errors);
            }
        }

        if (elementTextBox)
        {
            pdf::PDFContentEditorPaintDevice paintDevice(&contentStreamBuilder, mediaBox, mediaBoxMM);
            QPainter painter(&paintDevice);

            QList<pdf::PDFRenderError> errors;
            pdf::PDFTextLayoutGetter textLayoutGetter(nullptr, pageIndex);
            elementTextBox->drawPage(&painter, &m_scene, pageIndex, nullptr, textLayoutGetter, QTransform(), convertor, errors);
        }
    }

    QStringList errors = contentStreamBuilder.getErrors();
    contentStreamBuilder.clearErrors();

    if (!errors.empty())
    {
        const int errorCount = errors.size();
        if (errors.size() > 3)
        {
            errors.resize(3);
        }

        QString message = tr("Errors (%2) occured while creating content stream on page %3.<br>%1").arg(errors.join("<br>")).arg(errorCount).arg(pageIndex + 1);
        if (QMessageBox::question(m_dataExchangeInterface->getMainWindow(), tr("Error"), message, QMessageBox::Abort, QMessageBox::Ignore) == QMessageBox::Abort)
        {
            return false;
        }
    }

    pdf::PDFDictionaryBuilder fontDictionary = contentStreamBuilder.getFontDictionary();
    pdf::PDFDictionaryBuilder xobjectDictionary = contentStreamBuilder.getXObjectDictionary();
    pdf::PDFDictionaryBuilder graphicStateDictionary = contentStreamBuilder.getGraphicStateDictionary();
    pdf::PDFDictionaryBuilder shadingDictionary = contentStreamBuilder.getShadingDictionary();

    builder->replaceObjectsByReferences(fontDictionary);
    builder->replaceObjectsByReferences(xobjectDictionary);
    builder->replaceObjectsByReferences(graphicStateDictionary);
    builder->replaceObjectsByReferences(shadingDictionary);

    pdf::PDFArrayBuilder array;
    array.appendItem(pdf::PDFObject::createName("FlateDecode"));

    // Compress the content stream
    QByteArray compressedData = pdf::PDFFlateDecodeFilter::compress(contentStreamBuilder.getOutputContent());
    pdf::PDFDictionaryBuilder contentDictionary;
    contentDictionary.setEntry(pdf::PDFInplaceOrMemoryString("Length"), pdf::PDFObject::createInteger(compressedData.size()));
    contentDictionary.setEntry(pdf::PDFInplaceOrMemoryString("Filter"), pdf::PDFObject::createArray(qMove(array)));
    pdf::PDFObject contentObject = pdf::PDFObject::createStream(pdf::PDFStream(qMove(contentDictionary), qMove(compressedData)));

    pdf::PDFObject pageObject = builder->getObjectByReference(page->getPageReference());

    // The new resource dictionary is created from the current one (which can also
    // be inherited from the page tree), so resources, which are not regenerated by
    // the content stream builder - for example color spaces, patterns, shadings or
    // properties - are preserved. Only the regenerated categories are replaced.
    // The current resources cannot be merged by the merge operation below, because
    // they are usually an indirect object, which is replaced as a whole.
    pdf::PDFDictionaryBuilder resourcesDictionary;
    if (const pdf::PDFDictionary* currentResourcesDictionary = m_document->getDictionaryFromObject(page->getResources()))
    {
        resourcesDictionary = pdf::PDFDictionaryBuilder(*currentResourcesDictionary);
    }

    auto setResources = [&resourcesDictionary](const char* key, const pdf::PDFDictionaryBuilder& dictionary)
    {
        if (!dictionary.isEmpty())
        {
            resourcesDictionary.setEntry(pdf::PDFInplaceOrMemoryString(key),
                                         pdf::PDFObject::createDictionary(dictionary));
        }
    };

    setResources("Font", fontDictionary);
    setResources("XObject", xobjectDictionary);
    setResources("ExtGState", graphicStateDictionary);
    setResources("Shading", shadingDictionary);

    pdf::PDFObjectFactory factory;
    factory.beginDictionary();
    factory.beginDictionaryItem("Resources");
    factory << resourcesDictionary;
    factory.endDictionaryItem();

    factory.beginDictionaryItem("Contents");
    factory << builder->addObject(std::move(contentObject));
    factory.endDictionaryItem();

    factory.endDictionary();

    pageObject = pdf::PDFObjectManipulator::merge(pageObject, factory.takeObject(), pdf::PDFObjectManipulator::RemoveNullObjects);
    builder->setObject(page->getPageReference(), std::move(pageObject));

    return true;
}

bool EditorPlugin::hasUnwrittenChanges() const
{
    // While the page content editing is active, the edited content is held
    // by the scene only - it is written into the document when the editing
    // is finished.
    return m_scene.isActive();
}

bool EditorPlugin::writeUnwrittenChanges()
{
    // The first undo state is the initial state of the scene - if nothing
    // was changed, the content of the pages is not written again
    if (m_undoStates.size() <= 1)
    {
        return true;
    }

    pdf::PDFTemporaryValueChange guard(&m_isSaving, true);
    return writePageContentToDocument();
}

bool EditorPlugin::save()
{
    pdf::PDFTemporaryValueChange guard(&m_isSaving, true);

    // The first undo state is the initial state of the scene - nothing was changed,
    // so there is nothing to write and nothing to ask
    if (m_undoStates.size() <= 1)
    {
        return true;
    }

    auto answer = QMessageBox::question(m_dataExchangeInterface->getMainWindow(), tr("Confirm Changes"), tr("The changes to the page content will be written to the document. Do you want to continue?"), QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::Cancel);

    if (answer == QMessageBox::Cancel)
    {
        return false;
    }

    if (answer == QMessageBox::Yes)
    {
        return writePageContentToDocument();
    }

    return true;
}

bool EditorPlugin::writePageContentToDocument()
{
    pdf::PDFDocumentModifier modifier(m_document);
    pdf::PDFDocumentBuilder* builder = modifier.getBuilder();

    std::set<pdf::PDFInteger> pageIndices;
    for (const auto& item : m_editedPageContent)
    {
        pageIndices.insert(item.first);
    }

    std::map<pdf::PDFInteger, std::vector<const pdf::PDFPageContentElement*>> elementsByPage = m_scene.getElementsByPage();
    for (pdf::PDFInteger pageIndex : pageIndices)
    {
        if (m_editedPageContent.count(pageIndex) == 0)
        {
            continue;
        }

        std::vector<const pdf::PDFPageContentElement*> elements;
        auto it = elementsByPage.find(pageIndex);
        if (it != elementsByPage.cend())
        {
            elements = std::move(it->second);
        }

        if (!updatePageContent(pageIndex, elements, builder))
        {
            return false;
        }

        modifier.markReset();
    }

    pdf::PDFTemporaryValueChange restoreGuard(&m_isUndoRedoInProgress, true);
    clearUndoRedo();
    m_scene.clear();
    m_editedPageContent.clear();

    if (modifier.finalize())
    {
        pdf::PDFDocument document = *modifier.getDocument();
        pdf::PDFOptimizer optimizer(pdf::PDFOptimizer::DereferenceSimpleObjects |
                                    pdf::PDFOptimizer::RemoveNullObjects |
                                    pdf::PDFOptimizer::RemoveUnusedObjects |
                                    pdf::PDFOptimizer::MergeIdenticalObjects |
                                    pdf::PDFOptimizer::ShrinkObjectStorage, nullptr);
        optimizer.setDocument(&document);
        optimizer.optimize();
        document = optimizer.takeOptimizedDocument();

        const pdf::PDFModifiedDocument::ModificationFlags flags = modifier.getFlags() | pdf::PDFModifiedDocument::PreserveUndoRedo;
        Q_EMIT m_widget->getToolManager()->documentModified(pdf::PDFModifiedDocument(pdf::PDFDocumentPointer(new pdf::PDFDocument(std::move(document))), nullptr, flags));
    }

    return true;
}

void EditorPlugin::onSceneActivityChanged()
{
    updateActions();
}

void EditorPlugin::onSceneChanged(bool graphicsOnly)
{
    if (!graphicsOnly && !m_isUndoRedoInProgress && !m_isSaving)
    {
        createUndoStep();
    }

    if (!graphicsOnly)
    {
        updateActions();
    }

    if (m_editorWidget)
    {
        m_editorWidget->updateItemsInListWidget();
    }

    updateGraphics();
}

void EditorPlugin::onSceneSelectionChanged()
{
    if (m_editorWidget && m_sceneSelectionChangeEnabled)
    {
        m_editorWidget->setSelection(m_scene.getSelectedElementIds());
    }
}

void EditorPlugin::onWidgetSelectionChanged()
{
    Q_ASSERT(m_editorWidget);

    pdf::PDFTemporaryValueChange guard(&m_sceneSelectionChangeEnabled, false);
    m_scene.setSelectedElementIds(m_editorWidget->getSelection());
}

pdf::PDFWidgetTool* EditorPlugin::getActiveTool()
{
    for (pdf::PDFWidgetTool* currentTool : m_tools)
    {
        if (currentTool->isActive())
        {
            return currentTool;
        }
    }

    return nullptr;
}

void EditorPlugin::onToolActivityChanged()
{
    if (m_editorWidget)
    {
        pdf::PDFWidgetTool* activeTool = getActiveTool();

        const pdf::PDFPageContentElement* element = nullptr;
        pdf::PDFCreatePCElementTool* tool = qobject_cast<pdf::PDFCreatePCElementTool*>(activeTool);
        if (tool)
        {
            element = tool->getElement();
        }

        m_editorWidget->loadStyleFromElement(element);
    }
}

void EditorPlugin::onSceneEditElement(const std::set<pdf::PDFInteger>& elements)
{
    if (elements.empty())
    {
        return;
    }

    pdf::PDFPageContentElement* element = nullptr;
    for (pdf::PDFInteger id : elements)
    {
        element = m_scene.getElementById(id);
        if (element)
        {
            break;
        }
    }

    if (!element)
    {
        return;
    }

    // Text of the page is edited directly on the page
    if (startInPlaceTextEditing(element))
    {
        return;
    }

    std::unique_ptr<pdf::PDFPageContentElement> clonedElement(element->clone());
    if (pdf::PDFPageContentEditorStyleSettings::showEditElementStyleDialog(m_dataExchangeInterface->getMainWindow(), clonedElement.get()))
    {
        if (clonedElement->asElementEdited())
        {
            pdf::PDFPageContentElementEdited* editedElement = dynamic_cast<pdf::PDFPageContentElementEdited*>(clonedElement.get());
            if (editedElement->getElement()->asText())
            {
                if (!updateTextElement(editedElement))
                {
                    return;
                }
            }
        }

        m_scene.replaceElement(clonedElement.release());
        updateGraphics();
    }
}

bool EditorPlugin::startInPlaceTextEditing(pdf::PDFPageContentElement* element)
{
    finishInPlaceTextEditing(true);

    pdf::PDFPageContentElementEdited* editedElement = element->asElementEdited() ? dynamic_cast<pdf::PDFPageContentElementEdited*>(element) : nullptr;
    if (!editedElement)
    {
        return false;
    }

    const pdf::PDFEditedPageContentElementText* textElement = editedElement->getElement()->asText();
    if (!textElement)
    {
        return false;
    }

    // Lines of a paragraph are edited together, the text is laid out again
    if (startParagraphEditing(element))
    {
        return true;
    }

    std::vector<pdf::PDFEditedTextMarkup::TextLine> lines;
    if (!pdf::PDFEditedTextMarkup::parse(textElement->getItemsAsText(), lines) || lines.empty())
    {
        // Text has characters, which cannot be typed - it is edited in the dialog
        return false;
    }

    const pdf::PDFWidgetSnapshot snapshot = m_widget->getDrawWidgetProxy()->getSnapshot();
    const pdf::PDFWidgetSnapshot::SnapshotItem* pageSnapshot = snapshot.getPageSnapshot(element->getPageIndex());
    if (!pageSnapshot)
    {
        return false;
    }

    QWidget* drawWidget = m_widget->getDrawWidget()->getWidget();
    const QRectF textRect = pageSnapshot->pageToDeviceMatrix.mapRect(element->getBoundingBox());
    if (!textRect.isValid())
    {
        return false;
    }

    m_inPlaceElementId = element->getElementId();
    m_inPlaceTextLines = std::move(lines);

    QPlainTextEdit* textEdit = new QPlainTextEdit(drawWidget);
    textEdit->setObjectName("inPlaceTextEdit");
    textEdit->setFrameShape(QFrame::NoFrame);
    textEdit->setLineWrapMode(QPlainTextEdit::NoWrap);
    textEdit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    textEdit->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    textEdit->document()->setDocumentMargin(1.0);
    textEdit->setStyleSheet("QPlainTextEdit#inPlaceTextEdit { background: #ffffff; color: #000000; border: 2px solid #0b62c4; selection-background-color: #0b62c4; selection-color: #ffffff; }");
    textEdit->setToolTip(tr("Type the new text. Enter confirms, Esc cancels."));

    // Size of the font follows the height of the lines of the text on the screen
    const int lineCount = int(m_inPlaceTextLines.size());
    const qreal lineHeight = textRect.height() / lineCount;
    QFont font = textEdit->font();
    font.setPixelSize(qBound(9, qRound(lineHeight * 0.80), 96));
    textEdit->setFont(font);

    const QString plainText = pdf::PDFEditedTextMarkup::getPlainText(m_inPlaceTextLines);
    textEdit->setPlainText(plainText);

    // The editor covers only the text. It becomes wider, when the text becomes longer.
    const QFontMetrics fontMetrics(font);
    const int border = 3;
    const int extraWidth = pdf::PDFWidgetUtils::scaleDPI_x(drawWidget, 16);
    const int minimalWidth = qRound(textRect.width()) + 2 * border;
    const int left = qRound(textRect.left()) - border;
    const int top = qRound(textRect.top()) - border;
    const int height = qMax(qRound(textRect.height()), lineCount * fontMetrics.height()) + 2 * border;

    auto updateGeometry = [textEdit, drawWidget, fontMetrics, minimalWidth, extraWidth, left, top, height]()
    {
        int textWidth = 0;
        const QStringList texts = textEdit->toPlainText().split(QChar('\n'));
        for (const QString& text : texts)
        {
            textWidth = qMax(textWidth, fontMetrics.horizontalAdvance(text));
        }

        QRect geometry(left, top, qMax(minimalWidth, textWidth + extraWidth), height);
        geometry.setRight(qMin(geometry.right(), drawWidget->width() - 2));
        geometry.setBottom(qMin(geometry.bottom(), drawWidget->height() - 2));
        textEdit->setGeometry(geometry);
    };

    updateGeometry();
    connect(textEdit, &QPlainTextEdit::textChanged, textEdit, updateGeometry);

    textEdit->installEventFilter(this);
    textEdit->show();
    textEdit->raise();
    textEdit->setFocus();
    textEdit->selectAll();
    m_inPlaceTextEdit = textEdit;

    // The position of the editor is not valid, when the page is scrolled or zoomed
    connect(m_widget->getDrawWidgetProxy(), &pdf::PDFDrawWidgetProxy::drawSpaceChanged, textEdit, [this]() { finishInPlaceTextEditing(true); });
    return true;
}

void EditorPlugin::finishInPlaceTextEditing(bool commit)
{
    if (!m_inPlaceTextEdit)
    {
        return;
    }

    // The editor is released first - the functions below can be called again, when it loses the focus
    QPlainTextEdit* textEdit = m_inPlaceTextEdit;
    m_inPlaceTextEdit = nullptr;

    const QString text = textEdit->toPlainText();
    const pdf::PDFInteger elementId = m_inPlaceElementId;
    const std::vector<pdf::PDFEditedTextMarkup::TextLine> lines = std::move(m_inPlaceTextLines);
    std::unique_ptr<EditorParagraph> paragraph = std::move(m_inPlaceParagraph);
    m_inPlaceElementId = -1;
    m_inPlaceTextLines.clear();

    textEdit->removeEventFilter(this);
    textEdit->hide();
    textEdit->deleteLater();
    m_widget->getDrawWidget()->getWidget()->setFocus();

    if (paragraph)
    {
        // The paragraph is written only, when its words were changed (the line
        // breaks made by the layout of the editor are not changes)
        const QStringList newWords = text.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        const QStringList originalWords = paragraph->getPlainText().split(QChar(' '), Qt::SkipEmptyParts);

        if (!commit || !m_scene.isActive() || (newWords == originalWords && !text.contains(QChar('\n'))))
        {
            return;
        }

        if (!applyParagraphText(*paragraph, text))
        {
            QMessageBox::warning(m_dataExchangeInterface->getMainWindow(), tr("Edit Text"), tr("The new text of the paragraph cannot be written into the page. The page was not changed."));
        }
        return;
    }

    if (!commit || !m_scene.isActive() || text == pdf::PDFEditedTextMarkup::getPlainText(lines))
    {
        return;
    }

    const pdf::PDFPageContentElement* element = m_scene.getElementById(elementId);
    if (!element)
    {
        return;
    }

    std::unique_ptr<pdf::PDFPageContentElement> clonedElement(element->clone());
    pdf::PDFPageContentElementEdited* editedElement = dynamic_cast<pdf::PDFPageContentElementEdited*>(clonedElement.get());
    pdf::PDFEditedPageContentElementText* textElement = editedElement ? editedElement->getElement()->asText() : nullptr;
    if (!textElement)
    {
        return;
    }

    textElement->setItemsAsText(pdf::PDFEditedTextMarkup::create(lines, text));
    if (!updateTextElement(editedElement))
    {
        return;
    }

    m_scene.replaceElement(clonedElement.release());
    updateGraphics();
}

bool EditorPlugin::startParagraphEditing(pdf::PDFPageContentElement* element)
{
    const std::map<pdf::PDFInteger, std::vector<const pdf::PDFPageContentElement*>> elementsByPage = m_scene.getElementsByPage();
    const auto pageElementsIterator = elementsByPage.find(element->getPageIndex());
    if (pageElementsIterator == elementsByPage.cend())
    {
        return false;
    }

    std::unique_ptr<EditorParagraph> paragraph = std::make_unique<EditorParagraph>();
    if (!paragraph->build(element, pageElementsIterator->second))
    {
        return false;
    }

    // A single element alone is edited by the simple editor (it keeps all its codes)
    if (paragraph->isSingleLine() && paragraph->getLines().front().segments.size() == 1)
    {
        return false;
    }

    const pdf::PDFWidgetSnapshot snapshot = m_widget->getDrawWidgetProxy()->getSnapshot();
    const pdf::PDFWidgetSnapshot::SnapshotItem* pageSnapshot = snapshot.getPageSnapshot(element->getPageIndex());
    if (!pageSnapshot)
    {
        return false;
    }

    QWidget* drawWidget = m_widget->getDrawWidget()->getWidget();
    const QRectF paragraphRect = pageSnapshot->pageToDeviceMatrix.mapRect(paragraph->getBoundingBox());
    const QRectF columnRect = pageSnapshot->pageToDeviceMatrix.mapRect(QRectF(paragraph->getLeft(), paragraph->getBoundingBox().top(), paragraph->getRight() - paragraph->getLeft(), 1.0));
    if (!paragraphRect.isValid() || columnRect.width() <= 0.0)
    {
        return false;
    }

    QPlainTextEdit* textEdit = new QPlainTextEdit(drawWidget);
    textEdit->setObjectName("inPlaceTextEdit");
    textEdit->setFrameShape(QFrame::NoFrame);
    textEdit->setLineWrapMode(paragraph->isSingleLine() ? QPlainTextEdit::NoWrap : QPlainTextEdit::WidgetWidth);
    textEdit->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    textEdit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    textEdit->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    textEdit->document()->setDocumentMargin(1.0);
    textEdit->setStyleSheet("QPlainTextEdit#inPlaceTextEdit { background: #ffffff; color: #000000; border: 2px solid #0b62c4; selection-background-color: #0b62c4; selection-color: #ffffff; }");
    textEdit->setToolTip(tr("Type the new text of the paragraph, the lines are arranged automatically. Enter confirms, Shift+Enter starts a new line, Esc cancels."));

    // The font is chosen so that the longest line of the paragraph has the same
    // width in the editor as on the page - the editor breaks the lines similarly.
    const qreal scale = columnRect.width() / qMax(1e-6, paragraph->getRight() - paragraph->getLeft());
    const qreal linePitch = qMax<qreal>(8.0, paragraph->getLinePitch() * scale);
    QFont font = textEdit->font();
    font.setPixelSize(100);
    const QFontMetricsF referenceMetrics(font);
    qreal pixelSize = linePitch * 0.75;
    for (const EditorParagraph::Line& line : paragraph->getLines())
    {
        QString lineText;
        for (int index : line.segments)
        {
            lineText += paragraph->getSegments()[index].text;
        }

        const qreal referenceWidth = referenceMetrics.horizontalAdvance(lineText.trimmed());
        if (referenceWidth > 0.0 && lineText.trimmed().size() >= 8)
        {
            pixelSize = qMin(pixelSize, 100.0 * (line.endX - line.startX) * scale / referenceWidth);
        }
    }
    font.setPixelSize(qBound(8, qRound(pixelSize), 96));
    textEdit->setFont(font);
    textEdit->setPlainText(paragraph->getPlainText());

    const QFontMetrics fontMetrics(font);
    const int border = 3;
    const int left = qRound(qMin(paragraphRect.left(), columnRect.left())) - border;
    const int top = qRound(paragraphRect.top()) - border;
    const int width = qRound(columnRect.width()) + 2 * border + fontMetrics.averageCharWidth();
    const bool isSingleLine = paragraph->isSingleLine();

    auto updateGeometry = [textEdit, drawWidget, fontMetrics, left, top, width, border, isSingleLine]()
    {
        int editorWidth = width;
        if (isSingleLine)
        {
            editorWidth = qMax(width, fontMetrics.horizontalAdvance(textEdit->toPlainText()) + 2 * border + fontMetrics.averageCharWidth() * 2);
        }

        // Height of the editor follows the number of the lines of the text
        const int lineCount = qMax(1, int(textEdit->document()->documentLayout()->documentSize().height()));
        QRect geometry(left, top, editorWidth, lineCount * fontMetrics.lineSpacing() + 2 * border + 4);
        geometry.setRight(qMin(geometry.right(), drawWidget->width() - 2));
        geometry.setBottom(qMin(geometry.bottom(), drawWidget->height() - 2));
        textEdit->setGeometry(geometry);
    };

    textEdit->setGeometry(left, top, width, qRound(paragraphRect.height()) + 2 * border);
    updateGeometry();
    connect(textEdit, &QPlainTextEdit::textChanged, textEdit, updateGeometry);
    connect(textEdit->document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, textEdit, updateGeometry);

    m_inPlaceElementId = element->getElementId();
    m_inPlaceTextLines.clear();
    m_inPlaceParagraph = std::move(paragraph);

    textEdit->installEventFilter(this);
    textEdit->show();
    textEdit->raise();
    textEdit->setFocus();
    textEdit->selectAll();
    m_inPlaceTextEdit = textEdit;

    // The lines of the editor are known after the editor is displayed
    QTimer::singleShot(0, textEdit, updateGeometry);

    // The position of the editor is not valid, when the page is scrolled or zoomed
    connect(m_widget->getDrawWidgetProxy(), &pdf::PDFDrawWidgetProxy::drawSpaceChanged, textEdit, [this]() { finishInPlaceTextEditing(true); });
    return true;
}

bool EditorPlugin::applyParagraphText(const EditorParagraph& paragraph, const QString& text)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    auto restoreCursor = qScopeGuard([]() { QApplication::restoreOverrideCursor(); });

    struct CreatedElement
    {
        int source = -1;
        std::unique_ptr<pdf::PDFPageContentElement> element;
    };

    const std::vector<EditorParagraph::Segment>& segments = paragraph.getSegments();
    const std::vector<EditorParagraph::Line>& originalLines = paragraph.getLines();

    std::vector<CreatedElement> createdElements;
    std::set<int> keptSources;

    // Writes the parts of the line from the position, returns the right edge of the text
    // Extra space added to each gap between the words (justified lines)
    double extraGap = 0.0;

    auto placeLine = [&](const EditorParagraph::PlacedLine& line, double startX, std::vector<CreatedElement>& lineElements, double& left, double& right) -> bool
    {
        double x = startX;
        left = startX;
        right = startX;
        bool isFirst = true;

        // Previous part, which was written with the original text of its element
        int previousSource = -1;
        double previousX = 0.0;

        for (const EditorParagraph::PlacedSegment& placedSegment : line.segments)
        {
            const EditorParagraph::Segment& segment = segments[placedSegment.source];
            const QString& segmentText = placedSegment.text;

            // Parts, which followed each other on the original line, keep their distance
            // (for example a bullet and the text, a word and its superscript)
            if (previousSource != -1)
            {
                const double advance = paragraph.getOriginalAdvance(previousSource, placedSegment.source);
                if (advance > 0.0)
                {
                    x = previousX + advance;
                }
            }
            previousSource = -1;

            qsizetype leadingSpaces = 0;
            while (leadingSpaces < segmentText.size() && segmentText[leadingSpaces].isSpace())
            {
                ++leadingSpaces;
            }

            qsizetype trailingSpaces = 0;
            while (trailingSpaces < segmentText.size() - leadingSpaces && segmentText[segmentText.size() - 1 - trailingSpaces].isSpace())
            {
                ++trailingSpaces;
            }

            const QString coreText = segmentText.mid(leadingSpaces, segmentText.size() - leadingSpaces - trailingSpaces);
            if (coreText.isEmpty())
            {
                x += paragraph.estimateWidth(placedSegment.source, segmentText) + extraGap;
                continue;
            }

            if (leadingSpaces > 0)
            {
                x += paragraph.estimateWidth(placedSegment.source, segmentText.left(leadingSpaces)) + extraGap;
            }

            // The original text of the element (with its codes) is placed from its origin
            if (segmentText == segment.text)
            {
                previousSource = placedSegment.source;
                previousX = x - (leadingSpaces > 0 ? paragraph.estimateWidth(placedSegment.source, segmentText.left(leadingSpaces)) : 0.0);
            }

            std::unique_ptr<pdf::PDFPageContentElement> element(segment.element->clone());
            pdf::PDFPageContentElementEdited* editedElement = dynamic_cast<pdf::PDFPageContentElementEdited*>(element.get());
            pdf::PDFEditedPageContentElementText* textElement = editedElement ? editedElement->getElement()->asText() : nullptr;
            if (!textElement)
            {
                return false;
            }

            textElement->setItemsAsText(EditorParagraph::createMarkup(segment, QPointF(x, line.baseline + segment.rise), coreText));
            if (!updateTextElement(editedElement))
            {
                return false;
            }

            const QRectF boundingBox = element->getBoundingBox();
            if (isFirst)
            {
                left = boundingBox.isValid() ? boundingBox.left() : x;
                isFirst = false;
            }

            // The next part continues after the text (the bounding box does not contain the spaces)
            const double textRight = boundingBox.isValid() ? boundingBox.right() : x + paragraph.estimateWidth(placedSegment.source, coreText);
            right = qMax(right, textRight);
            x = textRight + (trailingSpaces > 0 ? paragraph.estimateWidth(placedSegment.source, segmentText.right(trailingSpaces)) + extraGap : 0.03 * segment.size);

            lineElements.push_back({ placedSegment.source, std::move(element) });
        }

        return true;
    };

    // Divides the line to the words, each word with the spaces after it is one part.
    // Returns the number of the gaps between the words.
    auto splitToWords = [](const EditorParagraph::PlacedLine& line, EditorParagraph::PlacedLine& wordLine) -> int
    {
        wordLine = line;
        wordLine.segments.clear();

        static const QRegularExpression expression("\\S+\\s*|\\s+");
        for (const EditorParagraph::PlacedSegment& placedSegment : line.segments)
        {
            QRegularExpressionMatchIterator iterator = expression.globalMatch(placedSegment.text);
            while (iterator.hasNext())
            {
                wordLine.segments.push_back({ placedSegment.source, iterator.next().captured(0) });
            }
        }

        // Spaces at the start and at the end of the line are not gaps
        while (!wordLine.segments.empty() && wordLine.segments.front().text.trimmed().isEmpty())
        {
            wordLine.segments.erase(wordLine.segments.begin());
        }
        while (!wordLine.segments.empty() && wordLine.segments.back().text.trimmed().isEmpty())
        {
            wordLine.segments.pop_back();
        }
        if (!wordLine.segments.empty())
        {
            QString& lastText = wordLine.segments.back().text;
            while (!lastText.isEmpty() && lastText.back().isSpace())
            {
                lastText.chop(1);
            }
        }

        int gaps = 0;
        for (const EditorParagraph::PlacedSegment& placedSegment : wordLine.segments)
        {
            if (!placedSegment.text.isEmpty() && (placedSegment.text.back().isSpace() || placedSegment.text.front().isSpace()))
            {
                ++gaps;
            }
        }
        return gaps;
    };

    double newLowestBaseline = 0.0;
    double widthFactor = 1.0;
    for (int iteration = 0; iteration < 4; ++iteration)
    {
        createdElements.clear();
        keptSources.clear();

        const std::vector<EditorParagraph::PlacedLine> lines = paragraph.layout(text, widthFactor);
        double overflow = 1.0;

        newLowestBaseline = std::numeric_limits<double>::max();
        for (const EditorParagraph::PlacedLine& placedLine : lines)
        {
            newLowestBaseline = qMin(newLowestBaseline, placedLine.baseline);
        }

        for (size_t lineIndex = 0; lineIndex < lines.size(); ++lineIndex)
        {
            const EditorParagraph::PlacedLine& line = lines[lineIndex];
            if (line.unchanged)
            {
                // Elements of the unchanged line are kept as they are
                for (int source : originalLines[lineIndex].segments)
                {
                    keptSources.insert(source);
                }
                continue;
            }

            double startX = line.startX;
            if (paragraph.isCentered())
            {
                double estimatedWidth = 0.0;
                for (const EditorParagraph::PlacedSegment& placedSegment : line.segments)
                {
                    estimatedWidth += paragraph.estimateWidth(placedSegment.source, placedSegment.text);
                }
                startX = paragraph.getCenter() - estimatedWidth * 0.5;
            }

            std::vector<CreatedElement> lineElements;
            double left = 0.0;
            double right = 0.0;
            if (!placeLine(line, startX, lineElements, left, right))
            {
                return false;
            }

            if (paragraph.isCentered())
            {
                // The line is moved, so its real width is centered
                const double shift = paragraph.getCenter() - (left + right) * 0.5;
                if (std::abs(shift) > 0.25)
                {
                    lineElements.clear();
                    if (!placeLine(line, startX + shift, lineElements, left, right))
                    {
                        return false;
                    }
                }
            }
            else if (!paragraph.isSingleLine() && paragraph.getRight() > startX &&
                     right > paragraph.getRight() + (paragraph.isJustified() ? 0.5 : qMax(0.6 * paragraph.getLines().front().size, 0.02 * (paragraph.getRight() - paragraph.getLeft()))))
            {
                overflow = qMax(overflow, (right - startX) / (paragraph.getRight() - startX));
            }

            if (paragraph.isJustified() && line.wrapped && right <= paragraph.getRight())
            {
                // Justified line: the remaining space is divided to the gaps between the words
                EditorParagraph::PlacedLine wordLine;
                const int gaps = splitToWords(line, wordLine);
                std::vector<CreatedElement> wordElements;
                double wordLeft = 0.0;
                double wordRight = 0.0;
                if (gaps > 0 && placeLine(wordLine, startX, wordElements, wordLeft, wordRight))
                {
                    const double gap = (paragraph.getRight() - wordRight) / double(gaps);
                    const double maximalGap = 1.2 * segments[line.segments.front().source].size;
                    if (gap > 0.0 && gap <= maximalGap)
                    {
                        extraGap = gap;
                        std::vector<CreatedElement> justifiedElements;
                        const bool isPlaced = placeLine(wordLine, startX, justifiedElements, wordLeft, wordRight);
                        extraGap = 0.0;
                        if (!isPlaced)
                        {
                            return false;
                        }
                        lineElements = std::move(justifiedElements);
                    }
                }
            }

            for (CreatedElement& createdElement : lineElements)
            {
                createdElements.push_back(std::move(createdElement));
            }
        }

        if (overflow <= 1.0 || iteration == 3)
        {
            break;
        }

        // Estimated widths were too small, the lines are made shorter
        widthFactor = widthFactor / overflow * 0.99;
    }

    // The first part written by an element replaces it, the other parts are new elements
    std::set<int> replacedSources;
    std::vector<pdf::PDFPageContentElement*> replacedElements;
    std::vector<pdf::PDFPageContentElement*> addedElements;
    for (CreatedElement& createdElement : createdElements)
    {
        if (!keptSources.count(createdElement.source) && !replacedSources.count(createdElement.source))
        {
            replacedSources.insert(createdElement.source);
            replacedElements.push_back(createdElement.element.release());
        }
        else
        {
            addedElements.push_back(createdElement.element.release());
        }
    }

    std::vector<pdf::PDFInteger> removedElements;
    for (const EditorParagraph::Line& line : originalLines)
    {
        for (int source : line.segments)
        {
            if (!keptSources.count(source) && !replacedSources.count(source))
            {
                removedElements.push_back(segments[source].elementId);
            }
        }
    }

    // The paragraph has more (or less) lines than before: the content below it
    // is moved, so the paragraph does not overlap it and no empty space remains
    bool isOverlapping = false;
    double oldLowestBaseline = std::numeric_limits<double>::max();
    for (const EditorParagraph::Line& line : originalLines)
    {
        oldLowestBaseline = qMin(oldLowestBaseline, line.baseline);
    }

    const double shift = newLowestBaseline - oldLowestBaseline;
    if (!paragraph.isSingleLine() && std::abs(shift) > 0.25 * paragraph.getLinePitch())
    {
        const pdf::PDFInteger pageIndex = segments[originalLines.front().segments.front()].element->getPageIndex();
        const std::map<pdf::PDFInteger, std::vector<const pdf::PDFPageContentElement*>> elementsByPage = m_scene.getElementsByPage();
        const auto pageElementsIterator = elementsByPage.find(pageIndex);
        const pdf::PDFPage* page = m_document->getCatalog()->getPage(pageIndex);

        std::set<pdf::PDFInteger> paragraphElements;
        for (const EditorParagraph::Line& line : originalLines)
        {
            for (int source : line.segments)
            {
                paragraphElements.insert(segments[source].elementId);
            }
        }

        if (pageElementsIterator != elementsByPage.cend() && page)
        {
            const QRectF pageRect = page->getMediaBox().normalized();
            const double pageBottom = qMin(pageRect.top(), pageRect.bottom());
            const double footerLimit = pageBottom + 0.07 * pageRect.height();
            const double paragraphLeft = paragraph.getLeft();
            const double paragraphRight = paragraph.getRight();
            const double firstLineSize = originalLines.front().size;

            std::vector<const pdf::PDFPageContentElement*> elementsBelow;
            double lowest = std::numeric_limits<double>::max();
            double nearestTop = std::numeric_limits<double>::lowest();
            bool hasFooter = false;

            for (const pdf::PDFPageContentElement* pageElement : pageElementsIterator->second)
            {
                if (paragraphElements.count(pageElement->getElementId()))
                {
                    continue;
                }

                const QRectF boundingBox = pageElement->getBoundingBox().normalized();
                if (!boundingBox.isValid())
                {
                    continue;
                }

                const double elementBottom = qMin(boundingBox.top(), boundingBox.bottom());
                const double elementTop = qMax(boundingBox.top(), boundingBox.bottom());

                // Only the content, which is whole below the last line of the paragraph
                if (elementTop > oldLowestBaseline - 0.1 * firstLineSize)
                {
                    continue;
                }

                // Footer of the page stays at its place
                if (elementTop < footerLimit)
                {
                    hasFooter = true;
                    continue;
                }

                // Only the content in the column of the paragraph
                const double overlap = qMin(boundingBox.right(), paragraphRight) - qMax(boundingBox.left(), paragraphLeft);
                if (overlap <= 0.5 * qMin(boundingBox.width(), paragraphRight - paragraphLeft))
                {
                    continue;
                }

                elementsBelow.push_back(pageElement);
                lowest = qMin(lowest, elementBottom);
                nearestTop = qMax(nearestTop, elementTop);
            }

            // The content, which follows the paragraph closely (the text flows), is moved
            // with the paragraph, so the distance between them is kept. The content, which
            // is far below the paragraph (free layout), is moved only when the paragraph
            // would be painted over it.
            const double descent = 0.3 * firstLineSize;
            const bool isFlowing = !elementsBelow.empty() && (oldLowestBaseline - descent) - nearestTop <= 2.5 * paragraph.getLinePitch();
            const bool isColliding = !elementsBelow.empty() && (newLowestBaseline - descent) < nearestTop;

            if (!elementsBelow.empty() && (isFlowing || isColliding))
            {
                // Is there a room on the page for the content moved down?
                const double limit = hasFooter ? footerLimit : pageBottom + 20.0;
                if (shift > 0.0 || lowest + shift >= limit)
                {
                    for (const pdf::PDFPageContentElement* pageElement : elementsBelow)
                    {
                        pdf::PDFPageContentElement* movedElement = pageElement->clone();
                        movedElement->performManipulation(pdf::PDFPageContentElement::Translate, QPointF(0.0, shift));
                        replacedElements.push_back(movedElement);
                    }
                }
                else
                {
                    isOverlapping = isColliding;
                }
            }
        }
    }

    // All the changes are one step of the undo
    {
        pdf::PDFTemporaryValueChange guard(&m_isUndoRedoInProgress, true);
        m_scene.removeElementsById(removedElements);
        m_scene.addElements(addedElements);
        m_scene.replaceElements(replacedElements);
    }

    createUndoStep();
    updateActions();
    if (m_editorWidget)
    {
        m_editorWidget->updateItemsInListWidget();
    }
    updateGraphics();

    if (isOverlapping)
    {
        restoreCursor.dismiss();
        QApplication::restoreOverrideCursor();
        QMessageBox::information(m_widget, tr("Edit Text"), tr("The paragraph has more lines than before and there is no room on the page to move the content below it. The paragraph can overlap the content below it: shorten the text, or undo the change."));
    }

    return true;
}

bool EditorPlugin::eventFilter(QObject* watched, QEvent* event)
{
    if (m_inPlaceTextEdit && watched == m_inPlaceTextEdit)
    {
        switch (event->type())
        {
            case QEvent::KeyPress:
            {
                QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
                if (keyEvent->key() == Qt::Key_Escape)
                {
                    finishInPlaceTextEditing(false);
                    return true;
                }

                // Shift + Enter moves to the next line of the text, Enter confirms
                if ((keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) && !keyEvent->modifiers().testFlag(Qt::ShiftModifier))
                {
                    finishInPlaceTextEditing(true);
                    return true;
                }
                break;
            }

            case QEvent::FocusOut:
                finishInPlaceTextEditing(true);
                break;

            default:
                break;
        }
    }

    return pdf::PDFPlugin::eventFilter(watched, event);
}

void EditorPlugin::onSceneEditSingleElement(pdf::PDFInteger elementId)
{
    onSceneEditElement({ elementId });
}

void EditorPlugin::onPenChanged(const QPen& pen)
{
    if (pdf::PDFCreatePCElementTool* activeTool = qobject_cast<pdf::PDFCreatePCElementTool*>(getActiveTool()))
    {
        activeTool->setPen(pen);
    }
}

void EditorPlugin::onBrushChanged(const QBrush& brush)
{
    if (pdf::PDFCreatePCElementTool* activeTool = qobject_cast<pdf::PDFCreatePCElementTool*>(getActiveTool()))
    {
        activeTool->setBrush(brush);
    }
}

void EditorPlugin::onFontChanged(const QFont& font)
{
    if (pdf::PDFCreatePCElementTool* activeTool = qobject_cast<pdf::PDFCreatePCElementTool*>(getActiveTool()))
    {
        activeTool->setFont(font);
    }
}

void EditorPlugin::onAlignmentChanged(Qt::Alignment alignment)
{
    if (pdf::PDFCreatePCElementTool* activeTool = qobject_cast<pdf::PDFCreatePCElementTool*>(getActiveTool()))
    {
        activeTool->setAlignment(alignment);
    }
}

void EditorPlugin::onTextAngleChanged(pdf::PDFReal angle)
{
    if (pdf::PDFCreatePCElementTool* activeTool = qobject_cast<pdf::PDFCreatePCElementTool*>(getActiveTool()))
    {
        activeTool->setTextAngle(angle);
    }
}

void EditorPlugin::onSelectedElementsFontChangeRequested(const QFont& font)
{
    modifySelectedTextBoxes([&font](pdf::PDFPageContentElementTextBox* textBox) { textBox->setFont(font); });
}

void EditorPlugin::onSelectedElementsAlignmentChangeRequested(Qt::Alignment alignment)
{
    modifySelectedTextBoxes([alignment](pdf::PDFPageContentElementTextBox* textBox) { textBox->setAlignment(alignment); });
}

void EditorPlugin::onSelectedElementsTextColorChangeRequested(const QColor& color)
{
    modifySelectedTextBoxes([&color](pdf::PDFPageContentElementTextBox* textBox)
    {
        QPen pen = textBox->getPen();
        pen.setColor(color);
        textBox->setPen(pen);
    });
}

void EditorPlugin::modifySelectedTextBoxes(const std::function<void(pdf::PDFPageContentElementTextBox*)>& modifier)
{
    std::vector<pdf::PDFPageContentElement*> modifiedElements;

    for (pdf::PDFInteger elementId : m_scene.getSelectedElementIds())
    {
        const pdf::PDFPageContentElement* element = m_scene.getElementById(elementId);
        if (!element || !element->asElementTextBox())
        {
            continue;
        }

        std::unique_ptr<pdf::PDFPageContentElement> modifiedElement(element->clone());
        modifier(dynamic_cast<pdf::PDFPageContentElementTextBox*>(modifiedElement.get()));
        modifiedElements.push_back(modifiedElement.release());
    }

    m_scene.replaceElements(std::move(modifiedElements));
}

void EditorPlugin::setActive(bool active)
{
    if (m_scene.isActive() != active)
    {
        // Abort active tool, if we are deactivating the plugin
        if (!active)
        {
            if (pdf::PDFWidgetTool* tool = m_widget->getToolManager()->getActiveTool())
            {
                auto it = std::find(m_tools.cbegin(), m_tools.cend(), tool);
                if (it != m_tools.cend())
                {
                    m_widget->getToolManager()->setActiveTool(nullptr);
                }
            }
        }

        // Another tool (for example highlighting) would take the mouse clicks
        // instead of the page content, so no tool is active when the editing starts
        if (active && m_widget->getToolManager()->getActiveTool())
        {
            m_widget->getToolManager()->setActiveTool(nullptr);
        }

        if (!active)
        {
            finishInPlaceTextEditing(false);
        }

        m_scene.setActive(active);
        if (!active)
        {
            clearUndoRedo();
            m_scene.clear();
            m_editedPageContent.clear();
        }
        else
        {
            clearUndoRedo();
            updateDockWidget();

            // The toolbox is for the advanced work, it is displayed on demand (message bar)
            m_editorWidget->hide();
            pdf::PDFTemporaryValueChange guard(&m_isUndoRedoInProgress, true);
            updateEditedPages();
            initializeUndoRedo();
        }

        m_actions[Activate]->setChecked(active);
        updateActions();
        updateMessageBar();

        // If editor is not active, remove the widget
        if (m_editorWidget && !active)
        {
            delete m_editorWidget;
            m_editorWidget = nullptr;
        }
    }
}

void EditorPlugin::updateMessageBar()
{
    const bool isActive = m_scene.isActive();

    if (!m_messageBar)
    {
        if (!isActive)
        {
            return;
        }

        // Colors of the message bar are fixed, so it is readable both in the light and in the dark theme
        QFrame* messageBar = new QFrame(m_widget);
        messageBar->setObjectName("editorMessageBar");
        messageBar->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
        messageBar->setStyleSheet("QFrame#editorMessageBar { background: #fff4ce; border: none; border-bottom: 1px solid #e5c365; }"
                                  "QFrame#editorMessageBar QLabel { color: #201f1e; background: transparent; }"
                                  "QFrame#editorMessageBar QLabel#editorMessageBarTitle { font-weight: bold; }"
                                  "QFrame#editorMessageBar QPushButton { color: #201f1e; background: #ffffff; border: 1px solid #8a8886; border-radius: 3px; padding: 4px 12px; }"
                                  "QFrame#editorMessageBar QPushButton:hover { background: #f3f2f1; }"
                                  "QFrame#editorMessageBar QPushButton:checked { background: #d0d0d0; }"
                                  "QFrame#editorMessageBar QPushButton#editorMessageBarApply { color: #ffffff; background: #0b2f5b; border-color: #0b2f5b; font-weight: bold; }"
                                  "QFrame#editorMessageBar QPushButton#editorMessageBarApply:hover { background: #154a8a; }");

        QLabel* titleLabel = new QLabel(tr("Editing is on."), messageBar);
        titleLabel->setObjectName("editorMessageBarTitle");

        QLabel* textLabel = new QLabel(tr("Double-click a text to type on it: the whole paragraph is edited and its lines are arranged automatically (Enter confirms, Shift+Enter starts a new line, Esc cancels). Click a text or an image to select it, drag it to move it, press Delete to remove it."), messageBar);
        textLabel->setObjectName("editorMessageBarText");
        textLabel->setWordWrap(true);

        QPushButton* applyButton = new QPushButton(tr("Apply changes"), messageBar);
        applyButton->setObjectName("editorMessageBarApply");
        applyButton->setToolTip(tr("Write the changes to the document and finish the editing."));
        applyButton->setFocusPolicy(Qt::NoFocus);

        QPushButton* discardButton = new QPushButton(tr("Discard changes"), messageBar);
        discardButton->setToolTip(tr("Finish the editing, the document stays as it was."));
        discardButton->setFocusPolicy(Qt::NoFocus);

        QPushButton* advancedButton = new QPushButton(tr("Advanced tools"), messageBar);
        advancedButton->setObjectName("editorMessageBarAdvanced");
        advancedButton->setCheckable(true);
        advancedButton->setToolTip(tr("Shows or hides the toolbox with the drawing tools, the alignment and the list of the page content."));
        advancedButton->setFocusPolicy(Qt::NoFocus);
        connect(advancedButton, &QPushButton::toggled, this, [this](bool checked)
        {
            if (m_editorWidget)
            {
                m_editorWidget->setVisible(checked);
            }
        });

        QHBoxLayout* messageBarLayout = new QHBoxLayout(messageBar);
        messageBarLayout->setContentsMargins(12, 6, 12, 6);
        messageBarLayout->setSpacing(10);
        messageBarLayout->addWidget(titleLabel);
        messageBarLayout->addWidget(textLabel, 1);
        messageBarLayout->addWidget(applyButton);
        messageBarLayout->addWidget(discardButton);
        messageBarLayout->addWidget(advancedButton);

        connect(applyButton, &QPushButton::clicked, this, &EditorPlugin::onApplyChangesClicked);
        connect(discardButton, &QPushButton::clicked, this, &EditorPlugin::onDiscardChangesClicked);

        m_widget->setTopPanel(messageBar);
        m_messageBar = messageBar;
    }

    if (isActive)
    {
        if (QLabel* textLabel = m_messageBar->findChild<QLabel*>("editorMessageBarText"))
        {
            QString text = tr("Double-click a text to type on it: the whole paragraph is edited and its lines are arranged automatically (Enter confirms, Shift+Enter starts a new line, Esc cancels). Click a text or an image to select it, drag it to move it, press Delete to remove it.");
            if (hasDocumentSoftMasks())
            {
                text += QString(" <b>%1</b>").arg(tr("This document has transparency effects (shadows): they can look different while you edit, they are kept when the changes are applied."));
            }
            textLabel->setText(text);
        }
    }

    // The toolbox is hidden, when the editing starts
    if (QPushButton* advancedButton = m_messageBar->findChild<QPushButton*>("editorMessageBarAdvanced"))
    {
        QSignalBlocker blocker(advancedButton);
        advancedButton->setChecked(false);
    }

    m_messageBar->setVisible(isActive);
}

bool EditorPlugin::hasDocumentSoftMasks() const
{
    if (!m_document)
    {
        return false;
    }

    const pdf::PDFCatalog* catalog = m_document->getCatalog();
    const size_t pageCount = catalog->getPageCount();
    for (size_t i = 0; i < pageCount; ++i)
    {
        const pdf::PDFDictionary* resources = m_document->getDictionaryFromObject(catalog->getPage(i)->getResources());
        if (!resources)
        {
            continue;
        }

        const pdf::PDFDictionary* graphicStates = m_document->getDictionaryFromObject(resources->get("ExtGState"));
        if (!graphicStates)
        {
            continue;
        }

        for (size_t j = 0; j < graphicStates->getCount(); ++j)
        {
            const pdf::PDFDictionary* graphicState = m_document->getDictionaryFromObject(graphicStates->getValue(j));
            if (!graphicState || !graphicState->hasKey("SMask"))
            {
                continue;
            }

            const pdf::PDFObject& softMask = m_document->getObject(graphicState->get("SMask"));
            if (softMask.isDictionary() || softMask.isStream())
            {
                return true;
            }
        }
    }

    return false;
}

void EditorPlugin::onApplyChangesClicked()
{
    if (!m_scene.isActive())
    {
        return;
    }

    if (writeUnwrittenChanges())
    {
        setActive(false);
    }
}

void EditorPlugin::onDiscardChangesClicked()
{
    if (!m_scene.isActive())
    {
        return;
    }

    // The first undo state is the initial state of the scene
    if (m_undoStates.size() > 1)
    {
        auto answer = QMessageBox::question(m_dataExchangeInterface->getMainWindow(), tr("Discard Changes"), tr("The changes to the page content will be lost. Do you want to continue?"), QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
        {
            return;
        }
    }

    setActive(false);
}

void EditorPlugin::onSetActive(bool active)
{
    if (m_scene.isActive() && !active && !save())
    {
        updateActions();
        m_actions[Activate]->setChecked(true);
        return;
    }

    setActive(active);
}

void EditorPlugin::onCreateMultipleElementsTriggered(bool enabled)
{
    for (pdf::PDFWidgetTool* tool : m_tools)
    {
        if (pdf::PDFCreatePCElementTool* createTool = qobject_cast<pdf::PDFCreatePCElementTool*>(tool))
        {
            createTool->setMultipleElementCreationEnabled(enabled);
        }
    }
}

void EditorPlugin::readSettings()
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QCoreApplication::organizationName(), QCoreApplication::applicationName());

    settings.beginGroup("EditorPlugin");
    const bool createMultipleElements = settings.value("CreateMultipleElements", false).toBool();
    settings.endGroup();

    m_actions[CreateMultipleElements]->setChecked(createMultipleElements);
    onCreateMultipleElementsTriggered(createMultipleElements);
}

void EditorPlugin::writeSettings()
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QCoreApplication::organizationName(), QCoreApplication::applicationName());

    settings.beginGroup("EditorPlugin");
    settings.setValue("CreateMultipleElements", m_actions[CreateMultipleElements]->isChecked());
    settings.endGroup();
}

void EditorPlugin::updateActions()
{
    m_actions[Activate]->setEnabled(m_document);

    if (!m_scene.isActive() || !m_document)
    {
        // Inactive scene - disable all except activate action and the settings
        // of the creation tools, which can be changed at any time
        for (QAction* action : m_actions)
        {
            if (action == m_actions[Activate])
            {
                action->setEnabled(m_widget && !m_widget->isAnySceneActive(&m_scene));
                continue;
            }

            if (action == m_actions[CreateMultipleElements])
            {
                continue;
            }

            action->setEnabled(false);
        }

        return;
    }

    const bool isSceneNonempty = !m_scene.isEmpty();
    const bool canUndo = !m_isSaving && !m_isUndoRedoInProgress && m_undoStates.size() > 1;
    const bool canRedo = !m_isSaving && !m_isUndoRedoInProgress && !m_redoStates.empty();

    // Tool actions
    for (auto actionId : { Text, FreehandCurve, AcceptMark, RejectMark,
                           Rectangle, RoundedRectangle, HorizontalLine,
                           VerticalLine, Line, Dot, SvgImage })
    {
        m_actions[actionId]->setEnabled(true);
    }

    m_actions[Undo]->setEnabled(canUndo);
    m_actions[Redo]->setEnabled(canRedo);

    // Clear action
    QAction* clearAction = m_actions[Clear];
    clearAction->setEnabled(isSceneNonempty);
}

void EditorPlugin::clearUndoRedo()
{
    m_undoStates.clear();
    m_redoStates.clear();
}

void EditorPlugin::initializeUndoRedo()
{
    clearUndoRedo();
    m_undoStates.emplace_back(m_scene.captureState());
}

void EditorPlugin::createUndoStep()
{
    m_undoStates.emplace_back(m_scene.captureState());
    m_redoStates.clear();

    while (m_undoStates.size() > MAX_UNDO_STEPS)
    {
        m_undoStates.erase(m_undoStates.begin());
    }
}

pdf::PDFPageContentScene::SceneState EditorPlugin::copySceneState(const pdf::PDFPageContentScene::SceneState& state) const
{
    pdf::PDFPageContentScene::SceneState copy;
    copy.selectedElementIds = state.selectedElementIds;
    copy.elements.reserve(state.elements.size());

    for (const auto& element : state.elements)
    {
        copy.elements.emplace_back(element->clone());
    }

    return copy;
}

void EditorPlugin::onUndoTriggered()
{
    if (m_undoStates.size() < 2)
    {
        return;
    }

    {
        pdf::PDFTemporaryValueChange guard(&m_isUndoRedoInProgress, true);
        m_redoStates.emplace_back(std::move(m_undoStates.back()));
        m_undoStates.pop_back();
        while (m_redoStates.size() > MAX_REDO_STEPS)
        {
            m_redoStates.erase(m_redoStates.begin());
        }

        m_scene.restoreState(copySceneState(m_undoStates.back()));
    }

    updateActions();
}

void EditorPlugin::onRedoTriggered()
{
    if (m_redoStates.empty())
    {
        return;
    }

    {
        pdf::PDFTemporaryValueChange guard(&m_isUndoRedoInProgress, true);
        pdf::PDFPageContentScene::SceneState state = std::move(m_redoStates.back());
        m_redoStates.pop_back();
        m_scene.restoreState(copySceneState(state));
        m_undoStates.emplace_back(std::move(state));
        while (m_undoStates.size() > MAX_UNDO_STEPS)
        {
            m_undoStates.erase(m_undoStates.begin());
        }
    }

    updateActions();
}

void EditorPlugin::updateGraphics()
{
    if (m_widget)
    {
        m_widget->getDrawWidget()->getWidget()->update();
    }
}

void EditorPlugin::updateDockWidget()
{
    if (m_editorWidget)
    {
        return;
    }

    m_editorWidget = new pdf::PDFPageContentEditorWidget(m_dataExchangeInterface->getMainWindow());
    m_editorWidget->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_dataExchangeInterface->getMainWindow()->addDockWidget(Qt::RightDockWidgetArea, m_editorWidget, Qt::Vertical);
    m_editorWidget->setFloating(false);
    m_editorWidget->setWindowTitle(tr("Editor Toolbox"));
    m_editorWidget->setScene(&m_scene);
    connect(m_editorWidget, &pdf::PDFPageContentEditorWidget::operationTriggered, &m_scene, &pdf::PDFPageContentScene::performOperation);
    connect(m_editorWidget, &pdf::PDFPageContentEditorWidget::itemSelectionChangedByUser, this, &EditorPlugin::onWidgetSelectionChanged);
    connect(m_editorWidget, &pdf::PDFPageContentEditorWidget::editElementRequest, this, &EditorPlugin::onSceneEditSingleElement);

    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::AlignTop))->setIcon(QIcon(":/resources/pce-align-top.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::AlignCenterVertically))->setIcon(QIcon(":/resources/pce-align-v-center.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::AlignBottom))->setIcon(QIcon(":/resources/pce-align-bottom.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::AlignLeft))->setIcon(QIcon(":/resources/pce-align-left.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::AlignCenterHorizontally))->setIcon(QIcon(":/resources/pce-align-h-center.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::AlignRight))->setIcon(QIcon(":/resources/pce-align-right.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::SetSameHeight))->setIcon(QIcon(":/resources/pce-same-height.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::SetSameWidth))->setIcon(QIcon(":/resources/pce-same-width.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::SetSameSize))->setIcon(QIcon(":/resources/pce-same-size.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::CenterHorizontally))->setIcon(QIcon(":/resources/pce-center-h.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::CenterVertically))->setIcon(QIcon(":/resources/pce-center-v.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::CenterHorAndVert))->setIcon(QIcon(":/resources/pce-center-vh.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::LayoutVertically))->setIcon(QIcon(":/resources/pce-layout-v.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::LayoutHorizontally))->setIcon(QIcon(":/resources/pce-layout-h.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::LayoutForm))->setIcon(QIcon(":/resources/pce-layout-form.svg"));
    m_editorWidget->getToolButtonForOperation(static_cast<int>(pdf::PDFPageContentElementManipulator::Operation::LayoutGrid))->setIcon(QIcon(":/resources/pce-layout-grid.svg"));

    for (QAction* action : m_actions)
    {
        m_editorWidget->addAction(action);
    }

    connect(m_editorWidget, &pdf::PDFPageContentEditorWidget::penChanged, this, &EditorPlugin::onPenChanged);
    connect(m_editorWidget, &pdf::PDFPageContentEditorWidget::brushChanged, this, &EditorPlugin::onBrushChanged);
    connect(m_editorWidget, &pdf::PDFPageContentEditorWidget::fontChanged, this, &EditorPlugin::onFontChanged);
    connect(m_editorWidget, &pdf::PDFPageContentEditorWidget::alignmentChanged, this, &EditorPlugin::onAlignmentChanged);
    connect(m_editorWidget, &pdf::PDFPageContentEditorWidget::textAngleChanged, this, &EditorPlugin::onTextAngleChanged);
    connect(m_editorWidget, &pdf::PDFPageContentEditorWidget::selectedElementsFontChangeRequested, this, &EditorPlugin::onSelectedElementsFontChangeRequested);
    connect(m_editorWidget, &pdf::PDFPageContentEditorWidget::selectedElementsAlignmentChangeRequested, this, &EditorPlugin::onSelectedElementsAlignmentChangeRequested);
    connect(m_editorWidget, &pdf::PDFPageContentEditorWidget::selectedElementsTextColorChangeRequested, this, &EditorPlugin::onSelectedElementsTextColorChangeRequested);
}

void EditorPlugin::updateEditedPages()
{
    if (!m_scene.isActive() || m_isSaving)
    {
        // Editor is not active or we are saving the document
        return;
    }

    std::vector<pdf::PDFInteger> currentPages = m_widget->getDrawWidget()->getCurrentPages();
    for (pdf::PDFInteger pageIndex : currentPages)
    {
        if (m_editedPageContent.count(pageIndex))
        {
            continue;
        }

        const pdf::PDFPage* page = m_document->getCatalog()->getPage(pageIndex);
        auto cms = m_widget->getDrawWidgetProxy()->getCMSManager()->getCurrentCMS();
        pdf::PDFPageContentEditorProcessor processor(page,
                                                     m_document,
                                                     m_widget->getDrawWidgetProxy()->getFontCache(),
                                                     m_widget->getDrawWidgetProxy()->getIccProfileCache(),
                                                     cms.data(),
                                                     m_widget->getDrawWidgetProxy()->getOptionalContentActivity(),
                                                     QTransform(),
                                                     pdf::PDFMeshQualitySettings());

        QList<pdf::PDFRenderError> errors = processor.processContents();
        Q_UNUSED(errors);

        m_editedPageContent[pageIndex] = processor.takeEditedPageContent();

        size_t elementCount = m_editedPageContent[pageIndex].getElementCount();
        for (size_t i = 0; i < elementCount; ++i)
        {
            pdf::PDFEditedPageContentElement* element = m_editedPageContent[pageIndex].getElement(i);
            pdf::PDFPageContentElementEdited* editedElement = new pdf::PDFPageContentElementEdited(element);
            editedElement->setPageIndex(pageIndex);
            m_scene.addElement(editedElement);
        }
    }
}

bool EditorPlugin::updateTextElement(pdf::PDFPageContentElementEdited* element)
{
    pdf::PDFPageContentElementEdited* elementEdited = dynamic_cast<pdf::PDFPageContentElementEdited*>(element);
    if (!elementEdited)
    {
        return false;
    }

    pdf::PDFEditedPageContentElementText* targetTextElement = elementEdited->getElement()->asText();

    if (!targetTextElement)
    {
        return false;
    }

    pdf::PDFDocumentModifier modifier(m_document);
    pdf::PDFDocumentBuilder* builder = modifier.getBuilder();

    if (!updatePageContent(element->getPageIndex(), { element }, builder))
    {
        return false;
    }

    if (modifier.finalize())
    {
        pdf::PDFDocument* document = modifier.getDocument().get();

        const pdf::PDFPage* page = document->getCatalog()->getPage(element->getPageIndex());
        auto cms = m_widget->getDrawWidgetProxy()->getCMSManager()->getCurrentCMS();
        pdf::PDFFontCache fontCache(64, 64);
        pdf::PDFICCProfileCache iccProfileCache;
        pdf::PDFOptionalContentActivity activity(document, pdf::OCUsage::View, nullptr);
        fontCache.setDocument(pdf::PDFModifiedDocument(document, &activity));
        iccProfileCache.setDocument(pdf::PDFModifiedDocument(document, &activity));
        pdf::PDFPageContentEditorProcessor processor(page, document, &fontCache, &iccProfileCache, cms.data(), &activity, QTransform(), pdf::PDFMeshQualitySettings());

        QList<pdf::PDFRenderError> errors = processor.processContents();
        Q_UNUSED(errors);

        pdf::PDFEditedPageContent content = processor.takeEditedPageContent();
        if (content.getElementCount() == 1)
        {
            pdf::PDFEditedPageContentElement* sourceElement = content.getElement(0);
            pdf::PDFEditedPageContentElementText* sourceElementText = sourceElement->asText();
            if (!sourceElementText)
            {
                return false;
            }
            targetTextElement->setState(sourceElementText->getState());
            targetTextElement->setTextPath(sourceElementText->getTextPath());
            targetTextElement->setItems(sourceElementText->getItems());
            targetTextElement->setTransform(sourceElementText->getTransform());
            targetTextElement->setClipPath(sourceElementText->getClipPath());

            // The font keys of the processed page can differ from the keys of the target
            // element (fonts are written under the keys of the page resources), so the
            // font resources and the text items as text must correspond to each other.
            // The processed document is temporary - font objects created only in it
            // (for example a fallback font) are not valid in the edited document.
            targetTextElement->setFontResources(pdf::PDFEditedPageContentElementText::getFontResourcesValidInDocument(sourceElementText->getFontResources(), document, m_document));
            targetTextElement->setItemsAsText(sourceElementText->getItemsAsText());
        }
        else
        {
            return false;
        }
    }

    return true;
}

void EditorPlugin::onDrawSpaceChanged()
{
    const size_t elementCount = m_scene.getElementIds().size();
    pdf::PDFTemporaryValueChange guard(&m_isUndoRedoInProgress, true);
    updateEditedPages();

    if (m_scene.getElementIds().size() != elementCount)
    {
        initializeUndoRedo();
        updateActions();
    }
}

}
