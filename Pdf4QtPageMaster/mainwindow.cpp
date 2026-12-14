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

#include "mainwindow.h"
#include "ui_mainwindow.h"

#include "aboutdialog.h"
#include "assembleoutputsettingsdialog.h"
#include "croppagesdialog.h"
#include "itempropertiesdialog.h"
#include "pdfpageimportdialog.h"
#include "selectoutlinetoregroupdialog.h"
#include "pageitempreviewrenderer.h"
#include "pdfpagegeometrydialog.h"

#include "pdfaction.h"
#include "pdfwidgetutils.h"
#include "pdfdocumentreader.h"
#include "pdfdocumentwriter.h"
#include "pdfimageoptimizer.h"
#include "pdfoutline.h"
#include "pdfprogress.h"
#include "pdfutils.h"

#include "documentconverter.h"
#include "pdfribbon.h"

#include <QActionGroup>
#include <QMenuBar>
#include <QToolButton>
#include <QLayout>
#include <array>

#include <QFileDialog>
#include <QApplication>
#include <QMessageBox>
#include <QInputDialog>
#include <QBuffer>
#include <QComboBox>
#include <QClipboard>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QToolBar>
#include <QDesktopServices>
#include <QImageReader>
#include <QPixmapCache>
#include <QSaveFile>
#include <QScreen>
#include <QGuiApplication>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFrame>
#include <QSettings>
#include <QMimeData>
#include <QTableView>
#include <QHeaderView>
#include <QAbstractScrollArea>
#include <QAbstractItemView>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QStandardPaths>
#include <QTimer>
#include <QHBoxLayout>
#include <QProgressDialog>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QPushButton>
#include <QDate>
#include <QDir>
#include <QRegularExpression>
#include <QSet>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSortFilterProxyModel>
#include <QSpinBox>
#include <QtConcurrent/QtConcurrent>

#include <map>
#include <tuple>

namespace pdfpagemaster
{

class MainWindowRecentHelper final
{
public:
    static constexpr int recentItemLimit = 10;

    static QString normalizedPath(const QString& path)
    {
        QFileInfo info(path);
        return info.exists() ? info.canonicalFilePath() : info.absoluteFilePath();
    }

    static void addPath(QStringList* paths, const QString& path)
    {
        const QString normalizedPath = MainWindowRecentHelper::normalizedPath(path);
        if (normalizedPath.isEmpty())
        {
            return;
        }

        paths->removeAll(normalizedPath);
        paths->prepend(normalizedPath);
        while (paths->size() > recentItemLimit)
        {
            paths->removeLast();
        }
    }

    static QString actionText(const QString& path)
    {
        return QDir::toNativeSeparators(path).replace("&", "&&");
    }
};

namespace mainwindow
{

enum class SplitMode
{
    EveryPage,
    EveryNPages,
    PageNumbers,
    TopLevelBookmarks,
    ApproximateSize
};

QString sanitizeOutputFileName(QString fileName)
{
    static const QRegularExpression invalidCharacters(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1F]"));
    static const QRegularExpression trailingDotsAndSpaces(QStringLiteral("[. ]+$"));
    static const QRegularExpression windowsReservedName(QStringLiteral("^(con|prn|aux|nul|com[1-9]|lpt[1-9])$"), QRegularExpression::CaseInsensitiveOption);

    fileName.replace(invalidCharacters, QStringLiteral("_"));
    while (fileName.contains(QStringLiteral("..")))
    {
        fileName.replace(QStringLiteral(".."), QStringLiteral("."));
    }

    fileName = fileName.trimmed();
    fileName.remove(trailingDotsAndSpaces);

    QFileInfo fileInfo(fileName);
    QString baseName = fileInfo.completeBaseName();
    const QString suffix = fileInfo.suffix();
    if (baseName.isEmpty())
    {
        baseName = QStringLiteral("document");
    }
    if (windowsReservedName.match(baseName).hasMatch())
    {
        baseName.append(QLatin1Char('_'));
    }

    return suffix.isEmpty() ? baseName : QStringLiteral("%1.%2").arg(baseName, suffix);
}

QString normalizedOutputPathKey(const QString& fileName)
{
    return QDir::cleanPath(fileName).toCaseFolded();
}

int pageRotationToInt(pdf::PageRotation rotation)
{
    return int(rotation);
}

pdf::PageRotation pageRotationFromInt(int value)
{
    switch (pdf::PageRotation(value))
    {
        case pdf::PageRotation::None:
        case pdf::PageRotation::Rotate90:
        case pdf::PageRotation::Rotate180:
        case pdf::PageRotation::Rotate270:
            return pdf::PageRotation(value);
        default:
            break;
    }

    return pdf::PageRotation::None;
}

QJsonObject sizeToJson(const QSizeF& size)
{
    QJsonObject object;
    object["width"] = size.width();
    object["height"] = size.height();
    return object;
}

QSizeF sizeFromJson(const QJsonObject& object, const QSizeF& fallback = QSizeF())
{
    return QSizeF(object["width"].toDouble(fallback.width()), object["height"].toDouble(fallback.height()));
}

QJsonObject pointToJson(const QPointF& point)
{
    QJsonObject object;
    object["x"] = point.x();
    object["y"] = point.y();
    return object;
}

QPointF pointFromJson(const QJsonObject& object, const QPointF& fallback = QPointF())
{
    return QPointF(object["x"].toDouble(fallback.x()), object["y"].toDouble(fallback.y()));
}

QJsonObject marginsToJson(const QMarginsF& margins)
{
    QJsonObject object;
    object["left"] = margins.left();
    object["top"] = margins.top();
    object["right"] = margins.right();
    object["bottom"] = margins.bottom();
    return object;
}

QMarginsF marginsFromJson(const QJsonObject& object, const QMarginsF& fallback = QMarginsF())
{
    return QMarginsF(object["left"].toDouble(fallback.left()),
                     object["top"].toDouble(fallback.top()),
                     object["right"].toDouble(fallback.right()),
                     object["bottom"].toDouble(fallback.bottom()));
}

QJsonObject pageGeometrySettingsToJson(const pdf::PDFPageGeometrySettings& settings)
{
    QJsonObject object;
    object["pageRange"] = settings.pageRange;
    object["pageSubset"] = int(settings.pageSubset);
    object["referenceBox"] = int(settings.referenceBox);
    object["applyMediaBox"] = settings.applyMediaBox;
    object["applyCropBox"] = settings.applyCropBox;
    object["applyBleedBox"] = settings.applyBleedBox;
    object["applyTrimBox"] = settings.applyTrimBox;
    object["applyArtBox"] = settings.applyArtBox;
    object["useTargetPageSize"] = settings.useTargetPageSize;
    object["targetPageSizeMM"] = sizeToJson(settings.targetPageSizeMM);
    object["marginsMM"] = marginsToJson(settings.marginsMM);
    object["anchor"] = int(settings.anchor);
    object["offsetMM"] = pointToJson(settings.offsetMM);
    object["scaleContent"] = settings.scaleContent;
    object["preserveAspectRatio"] = settings.preserveAspectRatio;
    object["scaleAnnotationsAndFormFields"] = settings.scaleAnnotationsAndFormFields;
    return object;
}

pdf::PDFPageGeometrySettings pageGeometrySettingsFromJson(const QJsonObject& object)
{
    pdf::PDFPageGeometrySettings settings;
    settings.pageRange = object["pageRange"].toString(settings.pageRange);
    settings.pageSubset = pdf::PDFPageGeometrySettings::PageSubset(object["pageSubset"].toInt(int(settings.pageSubset)));
    settings.referenceBox = pdf::PDFPageGeometrySettings::ReferenceBox(object["referenceBox"].toInt(int(settings.referenceBox)));
    settings.applyMediaBox = object["applyMediaBox"].toBool(settings.applyMediaBox);
    settings.applyCropBox = object["applyCropBox"].toBool(settings.applyCropBox);
    settings.applyBleedBox = object["applyBleedBox"].toBool(settings.applyBleedBox);
    settings.applyTrimBox = object["applyTrimBox"].toBool(settings.applyTrimBox);
    settings.applyArtBox = object["applyArtBox"].toBool(settings.applyArtBox);
    settings.useTargetPageSize = object["useTargetPageSize"].toBool(settings.useTargetPageSize);
    settings.targetPageSizeMM = sizeFromJson(object["targetPageSizeMM"].toObject(), settings.targetPageSizeMM);
    settings.marginsMM = marginsFromJson(object["marginsMM"].toObject(), settings.marginsMM);
    settings.anchor = pdf::PDFPageGeometrySettings::Anchor(object["anchor"].toInt(int(settings.anchor)));
    settings.offsetMM = pointFromJson(object["offsetMM"].toObject(), settings.offsetMM);
    settings.scaleContent = object["scaleContent"].toBool(settings.scaleContent);
    settings.preserveAspectRatio = object["preserveAspectRatio"].toBool(settings.preserveAspectRatio);
    settings.scaleAnnotationsAndFormFields = object["scaleAnnotationsAndFormFields"].toBool(settings.scaleAnnotationsAndFormFields);
    return settings;
}

void replaceInString(QString& templateString, QChar character, int number)
{
    int index = templateString.indexOf(character, 0, Qt::CaseSensitive);
    if (index != -1)
    {
        int lastIndex = templateString.lastIndexOf(character, -1, Qt::CaseSensitive);
        int count = lastIndex - index + 1;

        QString textNumber = QString::number(number);
        textNumber = textNumber.rightJustified(count, '0', false);

        templateString.remove(index, count);
        templateString.insert(index, textNumber);
    }
}

QString createOutputFileName(QString fileNameTemplate,
                             const QString& directory,
                             int outputIndex,
                             int groupIndex,
                             int sourceDocumentIndex,
                             int sourcePageIndex,
                             const QString& groupName,
                             const QString& sourceName,
                             const QString& sourceBase,
                             const QString& sourceExtension)
{
    replaceInString(fileNameTemplate, '#', outputIndex);
    replaceInString(fileNameTemplate, '@', sourcePageIndex);
    replaceInString(fileNameTemplate, '%', sourceDocumentIndex);

    fileNameTemplate.replace("{source_name}", sourceName);
    fileNameTemplate.replace("{source_base}", sourceBase);
    fileNameTemplate.replace("{source_ext}", sourceExtension);
    fileNameTemplate.replace("{source_page}", QString::number(sourcePageIndex));
    fileNameTemplate.replace("{output_index}", QString::number(outputIndex));
    fileNameTemplate.replace("{group_index}", QString::number(groupIndex));
    fileNameTemplate.replace("{group_name}", groupName);
    fileNameTemplate.replace("{date}", QDate::currentDate().toString(Qt::ISODate));

    if (!fileNameTemplate.endsWith(".pdf", Qt::CaseInsensitive))
    {
        fileNameTemplate += ".pdf";
    }

    fileNameTemplate = sanitizeOutputFileName(fileNameTemplate);
    QDir outputDirectory(directory);
    return outputDirectory.filePath(fileNameTemplate);
}

struct ExportJob
{
    std::map<int, DocumentItem> documents;
    std::map<int, ImageItem> images;
    std::vector<std::vector<pdf::PDFDocumentManipulator::AssembledPage>> assembledDocuments;
    std::vector<QString> outputFileNames;
    bool overwriteFiles = false;
    pdf::PDFDocumentManipulator::OutlineMode outlineMode = pdf::PDFDocumentManipulator::OutlineMode::DocumentParts;
    bool optimizeImages = false;
    pdf::PDFImageOptimizer::Settings imageOptimizationSettings;
    bool hasPageGeometrySettings = false;
    pdf::PDFPageGeometrySettings pageGeometrySettings;
    pdf::PDFProgress* progress = nullptr;
};

ExportResult createExportError(QString message)
{
    ExportResult result;
    result.success = false;
    result.errorMessage = qMove(message);
    return result;
}

ExportResult runExportJob(ExportJob job)
{
    pdf::PDFDocumentManipulator manipulator;
    manipulator.setOutlineMode(job.outlineMode);

    for (const auto& documentItem : job.documents)
    {
        manipulator.addDocument(documentItem.first, &documentItem.second.document);
    }
    for (const auto& imageItem : job.images)
    {
        manipulator.addImage(imageItem.first, imageItem.second.image);
    }

    std::vector<std::pair<QString, pdf::PDFDocument>> assembledDocumentStorage;
    assembledDocumentStorage.reserve(job.assembledDocuments.size());

    if (job.progress && !job.assembledDocuments.empty())
    {
        pdf::ProgressStartupInfo info;
        info.showDialog = true;
        info.text = QCoreApplication::translate("pdfpagemaster::MainWindow", "Assembling documents...");
        job.progress->start(job.assembledDocuments.size(), qMove(info));
    }

    for (size_t index = 0; index < job.assembledDocuments.size(); ++index)
    {
        pdf::PDFOperationResult currentResult = manipulator.assemble(job.assembledDocuments[index]);
        if (!currentResult)
        {
            if (job.progress)
            {
                job.progress->finish();
            }
            return createExportError(currentResult.getErrorMessage());
        }

        pdf::PDFDocument assembledDocument = manipulator.takeAssembledDocument();
        if (job.hasPageGeometrySettings)
        {
            const pdf::PDFOperationResult geometryResult = pdf::PDFPageGeometry::apply(&assembledDocument, job.pageGeometrySettings);
            if (!geometryResult)
            {
                if (job.progress)
                {
                    job.progress->finish();
                }
                return createExportError(geometryResult.getErrorMessage());
            }
        }

        assembledDocumentStorage.emplace_back(std::make_pair(job.outputFileNames[index], std::move(assembledDocument)));
        if (job.progress)
        {
            job.progress->step();
        }
    }

    if (job.progress && !job.assembledDocuments.empty())
    {
        job.progress->finish();
    }

    if (job.optimizeImages)
    {
        pdf::PDFImageOptimizer imageOptimizer;
        for (auto& assembledDocumentItem : assembledDocumentStorage)
        {
            assembledDocumentItem.second = imageOptimizer.optimize(&assembledDocumentItem.second, job.imageOptimizationSettings, {}, job.progress);
        }
    }

    ExportResult result;
    result.success = true;
    result.writtenFiles.reserve(int(assembledDocumentStorage.size()));

    if (job.progress && !assembledDocumentStorage.empty())
    {
        pdf::ProgressStartupInfo info;
        info.showDialog = true;
        info.text = QCoreApplication::translate("pdfpagemaster::MainWindow", "Writing documents...");
        job.progress->start(assembledDocumentStorage.size(), qMove(info));
    }

    for (const auto& assembledDocumentItem : assembledDocumentStorage)
    {
        const QString& fileName = assembledDocumentItem.first;
        const pdf::PDFDocument* document = &assembledDocumentItem.second;
        const bool isDocumentFileAlreadyExisting = QFile::exists(fileName);
        if (!job.overwriteFiles && isDocumentFileAlreadyExisting)
        {
            if (job.progress)
            {
                job.progress->finish();
            }
            return createExportError(QCoreApplication::translate("pdfpagemaster::MainWindow", "Document with filename '%1' already exists.").arg(fileName));
        }

        pdf::PDFDocumentWriter writer(nullptr);
        pdf::PDFOperationResult writeResult = writer.write(fileName, document, isDocumentFileAlreadyExisting);
        if (!writeResult)
        {
            if (job.progress)
            {
                job.progress->finish();
            }
            return createExportError(writeResult.getErrorMessage());
        }
        result.writtenFiles << fileName;
        if (job.progress)
        {
            job.progress->step();
        }
    }

    if (job.progress && !assembledDocumentStorage.empty())
    {
        job.progress->finish();
    }

    return result;
}

bool resolveOutlinePageIndex(const pdf::PDFDocument* document, const pdf::PDFOutlineItem* item, pdf::PDFInteger* pageIndex)
{
    if (!document || !item || !pageIndex)
    {
        return false;
    }

    const pdf::PDFAction* action = item->getAction();
    const pdf::PDFActionGoTo* actionGoto = dynamic_cast<const pdf::PDFActionGoTo*>(action);
    if (!actionGoto)
    {
        return false;
    }

    pdf::PDFDestination destination = actionGoto->getDestination();
    if (destination.getDestinationType() == pdf::DestinationType::Named)
    {
        if (const pdf::PDFDestination* targetDestination = document->getCatalog()->getNamedDestination(destination.getName()))
        {
            destination = *targetDestination;
        }
        else
        {
            return false;
        }
    }

    if (!destination.isValid())
    {
        return false;
    }

    const size_t resolvedPageIndex = document->getCatalog()->getPageIndexFromPageReference(destination.getPageReference());
    if (resolvedPageIndex == pdf::PDFCatalog::INVALID_PAGE_INDEX)
    {
        return false;
    }

    *pageIndex = pdf::PDFInteger(resolvedPageIndex + 1);
    return true;
}

std::vector<pdf::PDFInteger> getTopLevelBookmarkPageIndices(const pdf::PDFDocument* document)
{
    std::vector<pdf::PDFInteger> pageIndices;
    if (!document)
    {
        return pageIndices;
    }

    QSharedPointer<pdf::PDFOutlineItem> outlineRoot = document->getCatalog()->getOutlineRootPtr();
    if (!outlineRoot)
    {
        return pageIndices;
    }

    for (size_t i = 0; i < outlineRoot->getChildCount(); ++i)
    {
        pdf::PDFInteger pageIndex = 0;
        if (resolveOutlinePageIndex(document, outlineRoot->getChild(i), &pageIndex))
        {
            pageIndices.push_back(pageIndex);
        }
    }

    std::sort(pageIndices.begin(), pageIndices.end());
    pageIndices.erase(std::unique(pageIndices.begin(), pageIndices.end()), pageIndices.end());
    return pageIndices;
}

std::vector<int> parseSplitPagePositions(const QString& text, bool* ok)
{
    std::vector<int> positions;
    if (ok)
    {
        *ok = false;
    }

    const QStringList parts = text.split(QRegularExpression(QStringLiteral("[,;\\s]+")), Qt::SkipEmptyParts);
    for (const QString& part : parts)
    {
        bool isNumber = false;
        const int position = part.toInt(&isNumber);
        if (!isNumber || position < 1)
        {
            return {};
        }

        positions.push_back(position);
    }

    std::sort(positions.begin(), positions.end());
    positions.erase(std::unique(positions.begin(), positions.end()), positions.end());
    if (ok)
    {
        *ok = !positions.empty();
    }
    return positions;
}

}   // namespace mainwindow

using namespace mainwindow;

class WorkspaceFilterProxyModel : public QSortFilterProxyModel
{
public:
    explicit WorkspaceFilterProxyModel(QObject* parent) :
        QSortFilterProxyModel(parent)
    {
        setDynamicSortFilter(true);
        setSortCaseSensitivity(Qt::CaseInsensitive);
    }

    void setFilterText(const QString& text)
    {
        const QString simplifiedText = text.simplified().toCaseFolded();
        if (m_filterText != simplifiedText)
        {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
            beginFilterChange();
            m_filterText = simplifiedText;
            endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
            m_filterText = simplifiedText;
            invalidateRowsFilter();
#endif
        }
    }

    QString filterText() const { return m_filterText; }
    bool isFiltering() const { return !m_filterText.isEmpty(); }

    virtual QStringList mimeTypes() const override
    {
        return sourceModel() ? sourceModel()->mimeTypes() : QStringList();
    }

    virtual QMimeData* mimeData(const QModelIndexList& indexes) const override
    {
        if (!sourceModel())
        {
            return nullptr;
        }

        QModelIndexList sourceIndexes;
        sourceIndexes.reserve(indexes.size());
        for (const QModelIndex& index : indexes)
        {
            const QModelIndex sourceIndex = mapToSource(index);
            if (sourceIndex.isValid())
            {
                sourceIndexes << sourceIndex;
            }
        }
        return sourceModel()->mimeData(sourceIndexes);
    }

    virtual bool canDropMimeData(const QMimeData* data, Qt::DropAction action, int row, int column, const QModelIndex& parent) const override
    {
        if (!sourceModel())
        {
            return false;
        }

        int sourceRow = row;
        const QModelIndex sourceParent = mapToSource(parent);
        if (row >= 0)
        {
            sourceRow = row >= rowCount(parent) ? sourceModel()->rowCount(sourceParent)
                                                : mapToSource(index(row, 0, parent)).row();
        }
        return sourceModel()->canDropMimeData(data, action, sourceRow, column, sourceParent);
    }

    virtual bool dropMimeData(const QMimeData* data, Qt::DropAction action, int row, int column, const QModelIndex& parent) override
    {
        if (!sourceModel())
        {
            return false;
        }

        int sourceRow = row;
        const QModelIndex sourceParent = mapToSource(parent);
        if (row >= 0)
        {
            sourceRow = row >= rowCount(parent) ? sourceModel()->rowCount(sourceParent)
                                                : mapToSource(index(row, 0, parent)).row();
        }
        return sourceModel()->dropMimeData(data, action, sourceRow, column, sourceParent);
    }

    virtual Qt::DropActions supportedDropActions() const override
    {
        return sourceModel() ? sourceModel()->supportedDropActions() : Qt::DropActions();
    }

    virtual Qt::DropActions supportedDragActions() const override
    {
        return sourceModel() ? sourceModel()->supportedDragActions() : Qt::DropActions();
    }

protected:
    virtual bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override
    {
        if (m_filterText.isEmpty())
        {
            return true;
        }

        const PageItemModel* pageModel = qobject_cast<const PageItemModel*>(sourceModel());
        if (!pageModel)
        {
            return true;
        }

        const QModelIndex sourceIndex = pageModel->index(sourceRow, 0, sourceParent);
        const PageGroupItem* item = pageModel->getItem(sourceIndex);
        if (!item)
        {
            return false;
        }

        QStringList terms;
        for (int column = 0; column < PageItemModel::ColumnCount; ++column)
        {
            terms << pageModel->data(pageModel->index(sourceRow, column, sourceParent), Qt::DisplayRole).toString();
        }

        bool hasPortrait = false;
        bool hasLandscape = false;
        terms << (item->isGrouped() ? QObject::tr("Grouped") : QObject::tr("Ungrouped"));
        for (const PageGroupItem::GroupItem& groupItem : item->groups)
        {
            const QSizeF displayedPageSize = PageItemModel::getDisplayedPageDimensionsMM(groupItem);
            if (displayedPageSize.width() <= displayedPageSize.height())
            {
                hasPortrait = true;
                terms << QObject::tr("Portrait");
            }
            if (displayedPageSize.width() >= displayedPageSize.height())
            {
                hasLandscape = true;
                terms << QObject::tr("Landscape");
            }
        }

        const QString haystack = terms.join(QLatin1Char(' ')).toCaseFolded();
        const QStringList needles = m_filterText.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (const QString& needle : needles)
        {
            if (needle == QStringLiteral("grouped") || needle == QObject::tr("Grouped").toCaseFolded())
            {
                if (!item->isGrouped())
                {
                    return false;
                }
                continue;
            }
            if (needle == QStringLiteral("ungrouped") || needle == QObject::tr("Ungrouped").toCaseFolded())
            {
                if (item->isGrouped())
                {
                    return false;
                }
                continue;
            }
            if (needle == QStringLiteral("portrait") || needle == QObject::tr("Portrait").toCaseFolded())
            {
                if (!hasPortrait)
                {
                    return false;
                }
                continue;
            }
            if (needle == QStringLiteral("landscape") || needle == QObject::tr("Landscape").toCaseFolded())
            {
                if (!hasLandscape)
                {
                    return false;
                }
                continue;
            }
            if (!haystack.contains(needle))
            {
                return false;
            }
        }

        return true;
    }

private:
    QString m_filterText;
};

MainWindow::MainWindow(QWidget* parent) :
    QMainWindow(parent),
    ui(new Ui::MainWindow),
    m_model(new PageItemModel(this)),
    m_previewRenderer(new PageItemPreviewRenderer(m_model, this)),
    m_delegate(new PageItemDelegate(m_model, m_previewRenderer, this)),
    m_filterModel(new WorkspaceFilterProxyModel(this)),
    m_detailsView(new QTableView(this)),
    m_recentMenu(nullptr),
    m_searchEdit(new QLineEdit(this)),
    m_searchResultLabel(new QLabel(this)),
    m_exportProgress(new pdf::PDFProgress(this)),
    m_exportProgressBar(new QProgressBar(this)),
    m_exportProgressLabel(new QLabel(this)),
    m_exportWatcher(nullptr),
    m_dropFeedbackLabel(new QLabel(this)),
    m_dropInsertionMarker(new QFrame(this)),
    m_dropFeedbackViewport(nullptr),
    m_dropAction(Qt::IgnoreAction)
{
    ui->setupUi(this);

    m_delegate->setPageImageSize(getDefaultPageImageSize());
    m_filterModel->setSourceModel(m_model);

    m_exportProgressLabel->hide();
    m_exportProgressBar->setRange(0, 100);
    m_exportProgressBar->setValue(0);
    m_exportProgressBar->setMaximumWidth(pdf::PDFWidgetUtils::scaleDPI_x(this, 180));
    m_exportProgressBar->hide();
    statusBar()->addPermanentWidget(m_exportProgressLabel);
    statusBar()->addPermanentWidget(m_exportProgressBar);
    connect(m_exportProgress, &pdf::PDFProgress::progressStarted, this, &MainWindow::onExportProgressStarted, Qt::QueuedConnection);
    connect(m_exportProgress, &pdf::PDFProgress::progressStep, this, &MainWindow::onExportProgressStep, Qt::QueuedConnection);
    connect(m_exportProgress, &pdf::PDFProgress::progressFinished, this, &MainWindow::onExportProgressFinished, Qt::QueuedConnection);

    ui->documentItemsView->setModel(m_filterModel);
    ui->documentItemsView->setItemDelegate(m_delegate);
    ui->documentItemsView->setAcceptDrops(true);
    ui->documentItemsView->setDropIndicatorShown(true);
    ui->documentItemsView->setDragDropOverwriteMode(false);
    m_previewRenderer->setView(ui->documentItemsView);
    ui->documentItemsView->viewport()->installEventFilter(this);
    connect(m_previewRenderer, &PageItemPreviewRenderer::previewUpdated, this, &MainWindow::onPreviewUpdated);
    connect(ui->documentItemsView, &QListView::customContextMenuRequested, this, &MainWindow::onWorkspaceCustomContextMenuRequested);

    m_detailsView->setModel(m_filterModel);
    m_detailsView->setSelectionModel(ui->documentItemsView->selectionModel());
    m_detailsView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_detailsView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_detailsView->setDragEnabled(true);
    m_detailsView->setAcceptDrops(true);
    m_detailsView->setDragDropMode(QAbstractItemView::DragDrop);
    m_detailsView->setDragDropOverwriteMode(false);
    m_detailsView->setDefaultDropAction(Qt::MoveAction);
    m_detailsView->setDropIndicatorShown(true);
    m_detailsView->setSortingEnabled(false);
    m_detailsView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_detailsView->horizontalHeader()->setStretchLastSection(true);
    m_detailsView->verticalHeader()->hide();
    m_detailsView->hide();
    m_detailsView->viewport()->installEventFilter(this);
    ui->verticalLayout->addWidget(m_detailsView);
    connect(m_detailsView, &QTableView::customContextMenuRequested, this, &MainWindow::onWorkspaceCustomContextMenuRequested);

    m_dropFeedbackLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_dropFeedbackLabel->setAlignment(Qt::AlignCenter);
    m_dropFeedbackLabel->setMargin(pdf::PDFWidgetUtils::scaleDPI_x(this, 8));
    m_dropFeedbackLabel->hide();
    m_dropInsertionMarker->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_dropInsertionMarker->setFrameShape(QFrame::NoFrame);
    m_dropInsertionMarker->hide();

    setMinimumSize(pdf::PDFWidgetUtils::scaleDPI(this, QSize(800, 600)));

    ui->actionClear->setData(int(Operation::Clear));
    ui->actionCloneSelection->setData(int(Operation::CloneSelection));
    ui->actionRemoveSelection->setData(int(Operation::RemoveSelection));
    ui->actionReplaceSelection->setData(int(Operation::ReplaceSelection));
    ui->actionRestoreRemovedItems->setData(int(Operation::RestoreRemovedItems));
    ui->actionUndo->setData(int(Operation::Undo));
    ui->actionRedo->setData(int(Operation::Redo));
    ui->actionCut->setData(int(Operation::Cut));
    ui->actionCopy->setData(int(Operation::Copy));
    ui->actionPaste->setData(int(Operation::Paste));
    ui->actionRotate_Left->setData(int(Operation::RotateLeft));
    ui->actionRotate_Right->setData(int(Operation::RotateRight));
    ui->actionGroup->setData(int(Operation::Group));
    ui->actionUngroup->setData(int(Operation::Ungroup));
    ui->actionSelect_None->setData(int(Operation::SelectNone));
    ui->actionSelect_All->setData(int(Operation::SelectAll));
    ui->actionSelect_Even->setData(int(Operation::SelectEven));
    ui->actionSelect_Odd->setData(int(Operation::SelectOdd));
    ui->actionSelect_Portrait->setData(int(Operation::SelectPortrait));
    ui->actionSelect_Landscape->setData(int(Operation::SelectLandscape));
    ui->actionZoom_In->setData(int(Operation::ZoomIn));
    ui->actionZoom_Out->setData(int(Operation::ZoomOut));
    ui->actionUnited_Document->setData(int(Operation::Unite));
    ui->actionSeparate_to_Multiple_Documents->setData(int(Operation::Separate));
    ui->actionSeparate_to_Multiple_Documents_Grouped->setData(int(Operation::SeparateGrouped));
    ui->actionInsert_Image->setData(int(Operation::InsertImage));
    ui->actionInsert_Empty_Page->setData(int(Operation::InsertEmptyPage));
    ui->actionInsert_PDF->setData(int(Operation::InsertPDF));
    ui->actionPageGeometry->setData(int(Operation::ConfigurePageGeometry));
    ui->actionGet_Source->setData(int(Operation::GetSource));
    ui->actionBecomeASponsor->setData(int(Operation::BecomeSponsor));
    ui->actionAbout->setData(int(Operation::About));
    ui->actionInvert_Selection->setData(int(Operation::InvertSelection));
    ui->actionRegroup_Even_Odd->setData(int(Operation::RegroupEvenOdd));
    ui->actionRegroup_Reverse->setData(int(Operation::RegroupReversed));
    ui->actionRegroup_by_Page_Pairs->setData(int(Operation::RegroupPaired));
    ui->actionRegroup_by_Outline->setData(int(Operation::RegroupOutline));
    ui->actionRegroup_by_Alternating_Pages->setData(int(Operation::RegroupAlternatingPages));
    ui->actionRegroup_by_Alternating_Pages_Reversed_Order->setData(int(Operation::RegroupAlternatingPagesReversed));
    ui->actionPrepare_Icon_Theme->setData(int(Operation::PrepareIconTheme));
    ui->actionShow_Document_Title_in_Items->setData(int(Operation::ShowDocumentTitle));
    ui->actionSelectPageRange->setData(int(Operation::SelectPageRange));
    ui->actionSelectVisible->setData(int(Operation::SelectVisible));
    ui->actionResetRotation->setData(int(Operation::ResetRotation));
    ui->actionRenameGroup->setData(int(Operation::RenameGroup));
    ui->actionProperties->setData(int(Operation::Properties));
    ui->actionCropPages->setData(int(Operation::CropPages));
    ui->actionShowDetailsView->setData(int(Operation::ShowDetailsView));
    ui->actionInsertPDFPages->setData(int(Operation::InsertPDFPages));
    ui->actionSplit->setData(int(Operation::Split));
    ui->actionSortByFileName->setData(int(Operation::SortByFileName));
    ui->actionSortBySource->setData(int(Operation::SortBySource));
    ui->actionSortByPageNumber->setData(int(Operation::SortByPageNumber));
    ui->actionSortByType->setData(int(Operation::SortByType));
    ui->actionReverseOrder->setData(int(Operation::ReverseOrder));
    ui->actionSaveWorkspace->setData(int(Operation::SaveWorkspace));
    ui->actionOpenWorkspace->setData(int(Operation::OpenWorkspace));
    ui->actionSaveCheckpoint->setData(int(Operation::SaveCheckpoint));
    ui->actionLoadCheckpoint->setData(int(Operation::LoadCheckpoint));
    m_recentMenu = ui->menuRecent;

    m_iconTheme.registerAction(ui->actionAddDocuments, ":/pdfpagemaster/resources/open.svg");
    m_iconTheme.registerAction(ui->actionClose, ":/pdfpagemaster/resources/close.svg");
    m_iconTheme.registerAction(ui->actionCloneSelection, ":/pdfpagemaster/resources/clone-selection.svg");
    m_iconTheme.registerAction(ui->actionRemoveSelection, ":/pdfpagemaster/resources/remove-selection.svg");
    m_iconTheme.registerAction(ui->actionRestoreRemovedItems, ":/pdfpagemaster/resources/restore-removed-items.svg");
    m_iconTheme.registerAction(ui->actionInsert_PDF, ":/pdfpagemaster/resources/insert-page-from-pdf.svg");
    m_iconTheme.registerAction(ui->actionInsert_Image, ":/pdfpagemaster/resources/insert-image.svg");
    m_iconTheme.registerAction(ui->actionInsert_Empty_Page, ":/pdfpagemaster/resources/insert-empty-page.svg");
    m_iconTheme.registerAction(ui->actionCut, ":/pdfpagemaster/resources/cut.svg");
    m_iconTheme.registerAction(ui->actionCopy, ":/pdfpagemaster/resources/copy.svg");
    m_iconTheme.registerAction(ui->actionPaste, ":/pdfpagemaster/resources/paste.svg");
    m_iconTheme.registerAction(ui->actionReplaceSelection, ":/pdfpagemaster/resources/replace-selection.svg");
    m_iconTheme.registerAction(ui->actionSelect_None, ":/pdfpagemaster/resources/select-none.svg");
    m_iconTheme.registerAction(ui->actionSelect_All, ":/pdfpagemaster/resources/select-all.svg");
    m_iconTheme.registerAction(ui->actionSelectPageRange, ":/pdfpagemaster/resources/select-page-range.svg");
    m_iconTheme.registerAction(ui->actionSelect_Even, ":/pdfpagemaster/resources/select-even.svg");
    m_iconTheme.registerAction(ui->actionSelect_Odd, ":/pdfpagemaster/resources/select-odd.svg");
    m_iconTheme.registerAction(ui->actionSelect_Portrait, ":/pdfpagemaster/resources/select-portrait.svg");
    m_iconTheme.registerAction(ui->actionSelect_Landscape, ":/pdfpagemaster/resources/select-landscape.svg");
    m_iconTheme.registerAction(ui->actionRotate_Right, ":/pdfpagemaster/resources/rotate-right.svg");
    m_iconTheme.registerAction(ui->actionRotate_Left, ":/pdfpagemaster/resources/rotate-left.svg");
    m_iconTheme.registerAction(ui->actionResetRotation, ":/pdfpagemaster/resources/reset-rotation.svg");
    m_iconTheme.registerAction(ui->actionZoom_In, ":/pdfpagemaster/resources/zoom-in.svg");
    m_iconTheme.registerAction(ui->actionZoom_Out, ":/pdfpagemaster/resources/zoom-out.svg");
    m_iconTheme.registerAction(ui->actionPageGeometry, ":/pdfpagemaster/resources/page-geometry.svg");
    m_iconTheme.registerAction(ui->actionGet_Source, ":/pdfpagemaster/resources/get-source.svg");
    m_iconTheme.registerAction(ui->actionBecomeASponsor, ":/pdfpagemaster/resources/wallet.svg");
    m_iconTheme.registerAction(ui->actionAbout, ":/pdfpagemaster/resources/about.svg");
    m_iconTheme.registerAction(ui->actionUnited_Document, ":/pdfpagemaster/resources/make-united-document.svg");
    m_iconTheme.registerAction(ui->actionSeparate_to_Multiple_Documents, ":/pdfpagemaster/resources/make-separated-document.svg");
    m_iconTheme.registerAction(ui->actionSeparate_to_Multiple_Documents_Grouped, ":/pdfpagemaster/resources/make-separated-document-from-groups.svg");
    m_iconTheme.registerAction(ui->actionSplit, ":/pdfpagemaster/resources/split.svg");
    m_iconTheme.registerAction(ui->actionGroup, ":/pdfpagemaster/resources/group.svg");
    m_iconTheme.registerAction(ui->actionUngroup, ":/pdfpagemaster/resources/ungroup.svg");
    m_iconTheme.registerAction(ui->actionRenameGroup, ":/pdfpagemaster/resources/rename-group.svg");
    m_iconTheme.registerAction(ui->actionProperties, ":/pdfpagemaster/resources/properties.svg");
    m_iconTheme.registerAction(ui->actionCropPages, ":/pdfpagemaster/resources/crop-pages.svg");
    m_iconTheme.registerAction(ui->actionClear, ":/pdfpagemaster/resources/clear.svg");
    m_iconTheme.registerAction(ui->actionRegroup_Even_Odd, ":/pdfpagemaster/resources/regroup-even-odd.svg");
    m_iconTheme.registerAction(ui->actionRegroup_by_Page_Pairs, ":/pdfpagemaster/resources/regroup-pairs.svg");
    m_iconTheme.registerAction(ui->actionRegroup_by_Outline, ":/pdfpagemaster/resources/regroup-outline.svg");
    m_iconTheme.registerAction(ui->actionRegroup_by_Alternating_Pages, ":/pdfpagemaster/resources/regroup-alternating.svg");
    m_iconTheme.registerAction(ui->actionRegroup_by_Alternating_Pages_Reversed_Order, ":/pdfpagemaster/resources/regroup-alternating-reversed.svg");
    m_iconTheme.registerAction(ui->actionRegroup_Reverse, ":/pdfpagemaster/resources/regroup-reverse.svg");
    m_iconTheme.registerAction(ui->actionInvert_Selection, ":/pdfpagemaster/resources/invert-selection.svg");
    m_iconTheme.registerAction(ui->actionUndo, ":/pdfpagemaster/resources/undo.svg");
    m_iconTheme.registerAction(ui->actionRedo, ":/pdfpagemaster/resources/redo.svg");
    m_iconTheme.registerAction(ui->actionShow_Document_Title_in_Items, ":/pdfpagemaster/resources/show-document-title.svg");
    m_iconTheme.registerAction(ui->actionPrepare_Icon_Theme, ":/pdfpagemaster/resources/prepare-icon-theme.svg");
    m_iconTheme.registerAction(ui->actionSortByFileName, ":/pdfpagemaster/resources/sort-file-name.svg");
    m_iconTheme.registerAction(ui->actionSortBySource, ":/pdfpagemaster/resources/sort-source.svg");
    m_iconTheme.registerAction(ui->actionSortByPageNumber, ":/pdfpagemaster/resources/sort-page-number.svg");
    m_iconTheme.registerAction(ui->actionSortByType, ":/pdfpagemaster/resources/sort-type.svg");
    m_iconTheme.registerAction(ui->actionReverseOrder, ":/pdfpagemaster/resources/reverse-order.svg");
    m_iconTheme.registerAction(ui->actionShowDetailsView, ":/pdfpagemaster/resources/details-view.svg");
    m_iconTheme.registerAction(ui->actionInsertPDFPages, ":/pdfpagemaster/resources/insert-pdf-pages.svg");
    m_iconTheme.registerAction(ui->actionSaveWorkspace, ":/pdfpagemaster/resources/save-workspace.svg");
    m_iconTheme.registerAction(ui->actionOpenWorkspace, ":/pdfpagemaster/resources/open-workspace.svg");
    m_iconTheme.registerAction(ui->actionSaveCheckpoint, ":/pdfpagemaster/resources/save-checkpoint.svg");
    m_iconTheme.registerAction(ui->actionLoadCheckpoint, ":/pdfpagemaster/resources/load-checkpoint.svg");
    m_iconTheme.registerAction(ui->actionClearRecent, ":/pdfpagemaster/resources/clear-recent.svg");
    m_iconTheme.registerAction(ui->actionClearSearch, ":/pdfpagemaster/resources/clear-search.svg");
    m_iconTheme.registerAction(ui->actionSelectVisible, ":/pdfpagemaster/resources/select-visible.svg");

    m_iconTheme.setDirectory("pdfpagemaster_theme");
    m_iconTheme.setPrefix(":/pdfpagemaster/resources/");
    m_iconTheme.loadTheme();

    QToolBar* mainToolbar = addToolBar(tr("&Main"));
    mainToolbar->setObjectName("main_toolbar");
    mainToolbar->addAction(ui->actionAddDocuments);
    mainToolbar->addSeparator();
    mainToolbar->addActions({ ui->actionCloneSelection, ui->actionRemoveSelection });
    mainToolbar->addSeparator();
    mainToolbar->addActions({ ui->actionUndo, ui->actionRedo });
    mainToolbar->addSeparator();
    mainToolbar->addActions({ ui->actionCut, ui->actionCopy, ui->actionPaste });
    mainToolbar->addSeparator();
    mainToolbar->addActions({ ui->actionGroup, ui->actionUngroup });
    mainToolbar->addSeparator();
    mainToolbar->addAction(ui->actionPageGeometry);
    mainToolbar->addAction(ui->actionCropPages);
    mainToolbar->addAction(ui->actionProperties);
    QToolBar* insertToolbar = addToolBar(tr("&Insert"));
    insertToolbar->setObjectName("insert_toolbar");
    insertToolbar->addActions({ ui->actionInsert_PDF, ui->actionInsertPDFPages, ui->actionInsert_Image, ui->actionInsert_Empty_Page });
    QToolBar* selectToolbar = addToolBar(tr("&Select"));
    selectToolbar->setObjectName("select_toolbar");
    selectToolbar->addActions({ ui->actionSelect_None, ui->actionSelect_All, ui->actionSelectPageRange, ui->actionSelect_Even, ui->actionSelect_Odd, ui->actionSelect_Portrait, ui->actionSelect_Landscape, ui->actionInvert_Selection, ui->actionSelectVisible });
    QToolBar* regroupToolbar = addToolBar(tr("&Regroup"));
    regroupToolbar->setObjectName("regroup_toolbar");
    regroupToolbar->addActions({ ui->actionRegroup_Even_Odd, ui->actionRegroup_by_Page_Pairs, ui->actionRegroup_by_Outline, ui->actionRegroup_by_Alternating_Pages, ui->actionRegroup_by_Alternating_Pages_Reversed_Order, ui->actionRegroup_Reverse });
    QToolBar* arrangeToolbar = addToolBar(tr("&Arrange"));
    arrangeToolbar->setObjectName("arrange_toolbar");
    arrangeToolbar->addActions({ ui->actionSortByFileName, ui->actionSortBySource, ui->actionSortByPageNumber, ui->actionReverseOrder, ui->actionResetRotation });
    QToolBar* zoomToolbar = addToolBar(tr("&Zoom"));
    zoomToolbar->setObjectName("zoom_toolbar");
    zoomToolbar->addActions({ ui->actionZoom_In, ui->actionZoom_Out });
    QToolBar* makeToolbar = addToolBar(tr("Ma&ke"));
    makeToolbar->setObjectName("make_toolbar");
    makeToolbar->addActions({ ui->actionUnited_Document, ui->actionSeparate_to_Multiple_Documents, ui->actionSeparate_to_Multiple_Documents_Grouped, ui->actionSplit });
    QToolBar* searchToolbar = addToolBar(tr("&Search"));
    searchToolbar->setObjectName("search_toolbar");
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setPlaceholderText(tr("Search workspace"));
    m_searchEdit->setMinimumWidth(pdf::PDFWidgetUtils::scaleDPI_x(this, 180));
    m_searchResultLabel->setMinimumWidth(pdf::PDFWidgetUtils::scaleDPI_x(this, 90));
    searchToolbar->addWidget(new QLabel(tr("Search"), this));
    searchToolbar->addWidget(m_searchEdit);
    searchToolbar->addAction(ui->actionClearSearch);
    searchToolbar->addSeparator();
    searchToolbar->addWidget(m_searchResultLabel);

    QSize iconSize = pdf::PDFWidgetUtils::scaleDPI(this, QSize(24, 24));
    auto toolbars = findChildren<QToolBar*>();
    for (QToolBar* toolbar : toolbars)
    {
        toolbar->setIconSize(iconSize);
        ui->menuToolbars->addAction(toolbar->toggleViewAction());
    }

    connect(&m_mapper, &QSignalMapper::mappedInt, this, &MainWindow::onMappedActionTriggered);
    connect(ui->documentItemsView->selectionModel(), &QItemSelectionModel::selectionChanged, this, &MainWindow::updateActions);
    connect(m_model, &QAbstractItemModel::dataChanged, this, &MainWindow::updateActions);
    connect(m_model, &QAbstractItemModel::modelReset, this, &MainWindow::updateActions);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &MainWindow::updateActions);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &MainWindow::updateActions);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &MainWindow::updateSearchFilter);
    connect(ui->actionClearSearch, &QAction::triggered, m_searchEdit, &QLineEdit::clear);
    connect(m_filterModel, &QAbstractItemModel::modelReset, this, &MainWindow::updateSearchResultLabel);
    connect(m_filterModel, &QAbstractItemModel::rowsInserted, this, &MainWindow::updateSearchResultLabel);
    connect(m_filterModel, &QAbstractItemModel::rowsRemoved, this, &MainWindow::updateSearchResultLabel);
    connect(m_filterModel, &QAbstractItemModel::layoutChanged, this, &MainWindow::updateSearchResultLabel);
    connect(ui->actionClearRecent, &QAction::triggered, this, &MainWindow::onClearRecentTriggered);

    QList<QAction*> actions = findChildren<QAction*>();
    for (QAction* action : actions)
    {
        QVariant actionData = action->data();
        if (actionData.isValid())
        {
            connect(action, &QAction::triggered, &m_mapper, QOverload<>::of(&QSignalMapper::map));
            m_mapper.setMapping(action, actionData.toInt());
        }
    }

    if (pdf::PDFWidgetUtils::isDarkTheme())
    {
        pdf::PDFWidgetUtils::convertActionsForDarkTheme(actions, iconSize, qGuiApp->devicePixelRatio());
    }

    // Initialize pixmap cache size
    const int depth = 4; // 4 bytes (ARGB)
    const int reserveSize = 2; // Caching of two screens
    QSize size = QGuiApplication::primaryScreen()->availableVirtualSize();
    int bytes = size.width() * size.height() * depth * reserveSize;
    int kBytes = bytes / 1024;
    QPixmapCache::setCacheLimit(kBytes);

    loadSettings();
    createRibbon();
    updateRecentMenu();
    updateSearchFilter();
    updateActions();

#ifndef NDEBUG
    pdf::PDFWidgetUtils::checkMenuAccessibility(this);
#endif
}

MainWindow::~MainWindow()
{
    if (m_exportWatcher)
    {
        m_exportWatcher->waitForFinished();
        delete m_exportWatcher;
        m_exportWatcher = nullptr;
    }
    saveSettings();
    delete ui;
}

QSize MainWindow::getMinPageImageSize() const
{
    return pdf::PDFWidgetUtils::scaleDPI(this, QSize(40, 40));
}

QSize MainWindow::getDefaultPageImageSize() const
{
    return pdf::PDFWidgetUtils::scaleDPI(this, QSize(100, 100));
}

QSize MainWindow::getMaxPageImageSize() const
{
    return pdf::PDFWidgetUtils::scaleDPI(this, QSize(250, 250));
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == ui->documentItemsView && (event->type() == QEvent::Resize || event->type() == QEvent::Show))
    {
        // The hint of the empty window stays in the center of the view
        QTimer::singleShot(0, this, &MainWindow::updateEmptyStateWidget);
    }

    QAbstractItemView* dropView = getWorkspaceDropView(watched);
    if (!dropView)
    {
        return QMainWindow::eventFilter(watched, event);
    }

    switch (event->type())
    {
        case QEvent::DragEnter:
        case QEvent::DragMove:
        {
            QDragMoveEvent* dragEvent = static_cast<QDragMoveEvent*>(event);
            const QMimeData* mimeData = dragEvent->mimeData();
            if (isWorkspaceInternalDrop(mimeData))
            {
                const QPoint position = dragEvent->position().toPoint();
                const int insertProxyRow = getWorkspaceDropInsertProxyRow(dropView, position);
                updateWorkspaceDropFeedback(dropView, position, insertProxyRow, tr("Move items here"), true);
                dragEvent->setDropAction(Qt::MoveAction);
                dragEvent->accept();
                return true;
            }

            if (!isWorkspaceExternalDrop(mimeData))
            {
                hideWorkspaceDropFeedback();
                return QMainWindow::eventFilter(watched, event);
            }

            int unsupportedCount = 0;
            const QList<QUrl> supportedUrls = getSupportedWorkspaceDropUrls(mimeData, &unsupportedCount);
            const bool hasImage = mimeData->hasImage();
            const int supportedCount = supportedUrls.size() + (hasImage ? 1 : 0);
            if (supportedCount == 0)
            {
                hideWorkspaceDropFeedback();
                statusBar()->showMessage(tr("Unsupported files cannot be inserted."), 3000);
                dragEvent->ignore();
                return true;
            }

            const QPoint position = dragEvent->position().toPoint();
            const int insertProxyRow = getWorkspaceDropInsertProxyRow(dropView, position);
            QString message = hasImage && supportedUrls.empty() ? tr("Insert image here") :
                              tr("Insert %1 %2 here").arg(supportedCount).arg(supportedCount == 1 ? tr("file") : tr("files"));
            if (unsupportedCount > 0)
            {
                message += tr(" (%1 unsupported skipped)").arg(unsupportedCount);
                statusBar()->showMessage(tr("%1 unsupported file(s) will be skipped.").arg(unsupportedCount), 3000);
            }
            else
            {
                statusBar()->clearMessage();
            }

            updateWorkspaceDropFeedback(dropView, position, insertProxyRow, message, true);
            dragEvent->setDropAction(Qt::CopyAction);
            dragEvent->accept();
            return true;
        }

        case QEvent::DragLeave:
            hideWorkspaceDropFeedback();
            statusBar()->clearMessage();
            return QMainWindow::eventFilter(watched, event);

        case QEvent::Drop:
        {
            QDropEvent* dropEvent = static_cast<QDropEvent*>(event);
            const QMimeData* mimeData = dropEvent->mimeData();
            if (isWorkspaceInternalDrop(mimeData))
            {
                const int insertSourceRow = getWorkspaceDropInsertSourceRow(dropView, dropEvent->position().toPoint());
                const bool dropped = dropWorkspaceInternalMimeData(mimeData, insertSourceRow);
                hideWorkspaceDropFeedback();
                if (dropped)
                {
                    dropEvent->setDropAction(Qt::MoveAction);
                    dropEvent->accept();
                }
                else
                {
                    dropEvent->ignore();
                }
                return true;
            }

            if (!isWorkspaceExternalDrop(mimeData))
            {
                hideWorkspaceDropFeedback();
                return QMainWindow::eventFilter(watched, event);
            }

            const int insertSourceRow = getWorkspaceDropInsertSourceRow(dropView, dropEvent->position().toPoint());
            const bool dropped = dropWorkspaceExternalMimeData(mimeData, insertSourceRow);
            hideWorkspaceDropFeedback();
            if (dropped)
            {
                statusBar()->showMessage(tr("Files inserted."), 2000);
                dropEvent->setDropAction(Qt::CopyAction);
                dropEvent->accept();
            }
            else
            {
                statusBar()->showMessage(tr("No supported files were inserted."), 3000);
                dropEvent->ignore();
            }
            return true;
        }

        case QEvent::Hide:
        case QEvent::Resize:
            hideWorkspaceDropFeedback();
            break;

        default:
            break;
    }

    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::resizeEvent(QResizeEvent* resizeEvent)
{
    QMainWindow::resizeEvent(resizeEvent);

    ui->documentItemsView->doItemsLayout();
}

pdf::PDFImageOptimizer::Settings MainWindow::getQualitySettings(Quality quality)
{
    pdf::PDFImageOptimizer::Settings settings = pdf::PDFImageOptimizer::Settings::createDefault();
    settings.enabled = quality != QualityOriginal;

    int imageDpi = 150;
    int bitonalDpi = 300;
    int jpegQuality = 85;

    switch (quality)
    {
        case QualityOriginal:
        case QualityHigh:
            imageDpi = 200;
            jpegQuality = 90;
            break;

        case QualityMedium:
            imageDpi = 150;
            jpegQuality = 75;
            break;

        case QualityLow:
            imageDpi = 96;
            bitonalDpi = 200;
            jpegQuality = 50;
            settings.goal = pdf::PDFImageOptimizer::OptimizationGoal::MinimumSize;
            break;
    }

    settings.colorProfile.targetDpi = imageDpi;
    settings.grayProfile.targetDpi = imageDpi;
    settings.bitonalProfile.targetDpi = bitonalDpi;
    settings.colorProfile.jpegQuality = jpegQuality;
    settings.grayProfile.jpegQuality = jpegQuality;
    return settings;
}

void MainWindow::createRibbon()
{
    using pdfviewer::PDFRibbon;
    using pdfviewer::PDFRibbonGroup;
    using pdfviewer::PDFRibbonPage;

    PDFRibbon* ribbon = new PDFRibbon(this);
    ribbon->addQuickAccessAction(ui->actionUndo, tr("Undo"), tr("Undoes the last change."));
    ribbon->addQuickAccessAction(ui->actionRedo, tr("Redo"), tr("Repeats the change, which was undone."));

    QWidget* searchWidget = new QWidget(this);
    QHBoxLayout* searchLayout = new QHBoxLayout(searchWidget);
    searchLayout->setContentsMargins(0, 0, 0, 0);
    searchLayout->addWidget(m_searchEdit);
    searchLayout->addWidget(m_searchResultLabel);
    ribbon->setCornerWidget(searchWidget);

    // Home
    PDFRibbonPage* homePage = ribbon->addPage(tr("Home"));

    PDFRibbonGroup* filesGroup = homePage->addGroup(tr("Files"));
    filesGroup->addLargeAction(ui->actionAddDocuments, tr("Add Files"), tr("Adds files: PDF, Word, Excel, PowerPoint, images, text. The files can be also dragged into the window."));
    filesGroup->addSmallAction(ui->actionInsert_Image, tr("Add Image"), tr("Adds an image as a new page."));
    filesGroup->addSmallAction(ui->actionInsert_Empty_Page, tr("Empty Page"), tr("Adds an empty page."));
    filesGroup->addSmallAction(ui->actionInsertPDFPages, tr("Pages from PDF"), tr("Adds only some pages of a PDF document."));
    filesGroup->addLargeAction(ui->actionClear, tr("Remove All"), tr("Removes all files from the window and starts again."));

    PDFRibbonGroup* pagesGroup = homePage->addGroup(tr("Pages"));
    pagesGroup->addLargeAction(ui->actionRotate_Left, tr("Rotate Left"), tr("Rotates the selected pages by 90 degrees to the left."));
    pagesGroup->addLargeAction(ui->actionRotate_Right, tr("Rotate Right"), tr("Rotates the selected pages by 90 degrees to the right."));
    pagesGroup->addLargeAction(ui->actionRemoveSelection, tr("Delete Pages"), tr("Removes the selected pages."));
    pagesGroup->addSmallAction(ui->actionCloneSelection, tr("Duplicate"), tr("Creates a copy of the selected pages."));
    pagesGroup->addSmallAction(ui->actionRestoreRemovedItems, tr("Restore Deleted"), tr("Returns the pages, which were removed."));
    pagesGroup->addSmallAction(ui->actionResetRotation, tr("Reset Rotation"), tr("Cancels the rotation of the selected pages."));

    PDFRibbonGroup* separateGroup = homePage->addGroup(tr("Separate Pages"));
    separateGroup->addLargeAction(ui->actionUngroup, tr("Show All Pages"), tr("Shows each page of the selected documents separately, so the pages can be sorted, rotated and removed one by one."));

    PDFRibbonGroup* selectGroup = homePage->addGroup(tr("Select"));
    selectGroup->addSmallAction(ui->actionSelect_All, tr("Select All"), tr("Selects all pages."));
    selectGroup->addSmallAction(ui->actionSelect_None, tr("Select None"), tr("Cancels the selection."));
    selectGroup->addSmallAction(ui->actionSelectPageRange, tr("Page Range"), tr("Selects the pages by their numbers, for example 1-5, 8."));
    selectGroup->addSmallMenu(ui->actionSelect_Even->icon(), tr("More"), tr("More selections: even, odd, portrait and landscape pages."),
                              { ui->actionSelect_Even, ui->actionSelect_Odd, ui->actionSelect_Portrait, ui->actionSelect_Landscape, ui->actionInvert_Selection, ui->actionSelectVisible });

    // Quality of the created documents
    QActionGroup* qualityGroup = new QActionGroup(this);
    qualityGroup->setExclusive(true);

    const std::array<std::pair<Quality, QString>, 4> qualities =
    {
        std::make_pair(QualityOriginal, tr("Original (no compression)")),
        std::make_pair(QualityHigh, tr("High (larger file)")),
        std::make_pair(QualityMedium, tr("Medium (e-mail)")),
        std::make_pair(QualityLow, tr("Low (smallest file)"))
    };

    QList<QAction*> qualityActions;
    for (const auto& quality : qualities)
    {
        QAction* action = new QAction(quality.second, this);
        action->setCheckable(true);
        action->setChecked(quality.first == m_settings.quality);
        action->setData(QVariant());
        qualityGroup->addAction(action);
        qualityActions << action;

        const Quality value = quality.first;
        connect(action, &QAction::triggered, this, [this, value]()
        {
            m_settings.quality = value;
            updateQualityButton();
            saveSettings();
        });
    }

    PDFRibbonGroup* saveGroup = homePage->addGroup(tr("Create PDF"));
    m_qualityButton = saveGroup->addLargeMenu(getRibbonIcon(":/pdfpagemaster/resources/quality.svg"), tr("Quality"), tr("Quality of the images in the created PDF documents. A lower quality means a smaller file."), qualityActions);
    saveGroup->addLargeAction(ui->actionUnited_Document, tr("Save as One PDF"), tr("Creates one PDF document from all pages, in the order shown in the window."));
    saveGroup->addLargeAction(ui->actionSplit, tr("Split"), tr("Divides the pages into more PDF documents: every page, every N pages, at page numbers, by bookmarks or by size."));
    saveGroup->addSmallAction(ui->actionSeparate_to_Multiple_Documents, tr("One PDF per Item"), tr("Creates a separate PDF document from each item of the window."));
    saveGroup->addSmallAction(ui->actionSeparate_to_Multiple_Documents_Grouped, tr("One PDF per Group"), tr("Creates a separate PDF document from each group of the pages."));

    createWorkspaceHelpers(qualityActions);
    updateQualityButton();

    // Organize
    PDFRibbonPage* organizePage = ribbon->addPage(tr("Organize"));

    PDFRibbonGroup* clipboardGroup = organizePage->addGroup(tr("Clipboard"));
    clipboardGroup->addSmallAction(ui->actionCut, tr("Cut"), tr("Cuts the selected pages."));
    clipboardGroup->addSmallAction(ui->actionCopy, tr("Copy"), tr("Copies the selected pages."));
    clipboardGroup->addSmallAction(ui->actionPaste, tr("Paste"), tr("Pastes the pages after the selected page."));

    PDFRibbonGroup* sortGroup = organizePage->addGroup(tr("Sort"));
    sortGroup->addLargeAction(ui->actionSortByFileName, tr("By File Name"), tr("Sorts the items by the names of their files."));
    sortGroup->addLargeAction(ui->actionReverseOrder, tr("Reverse Order"), tr("Reverses the order of the items."));
    sortGroup->addSmallAction(ui->actionSortBySource, tr("By Source"), tr("Sorts the items by their source documents."));
    sortGroup->addSmallAction(ui->actionSortByPageNumber, tr("By Page Number"), tr("Sorts the items by their page numbers."));
    sortGroup->addSmallAction(ui->actionSortByType, tr("By Type"), tr("Sorts the items by their type (documents, images, empty pages)."));

    PDFRibbonGroup* groupGroup = organizePage->addGroup(tr("Groups"));
    groupGroup->addLargeAction(ui->actionGroup, tr("Group"), tr("Joins the selected pages into one item."));
    groupGroup->addLargeAction(ui->actionUngroup, tr("Ungroup"), tr("Shows each page of the selected items separately."));
    groupGroup->addSmallAction(ui->actionRenameGroup, tr("Rename Group"), tr("Changes the name of the selected group."));
    groupGroup->addSmallMenu(ui->actionRegroup_Even_Odd->icon(), tr("Regroup"), tr("Rearranges the pages: even and odd pages, pairs, by bookmarks, alternating pages (scans of two-sided documents)."),
                             { ui->actionRegroup_Even_Odd, ui->actionRegroup_by_Page_Pairs, ui->actionRegroup_by_Outline, ui->actionRegroup_by_Alternating_Pages,
                               ui->actionRegroup_by_Alternating_Pages_Reversed_Order, ui->actionRegroup_Reverse });

    PDFRibbonGroup* pageSetupGroup = organizePage->addGroup(tr("Page Setup"));
    pageSetupGroup->addLargeAction(ui->actionPageGeometry, tr("Page Size"), tr("Sets the size of the pages, the margins and the placement of the content in the created documents."));
    pageSetupGroup->addLargeAction(ui->actionCropPages, tr("Crop"), tr("Crops the margins of the selected pages."));
    pageSetupGroup->addLargeAction(ui->actionProperties, tr("Properties"), tr("Shows the properties of the selected item."));
    pageSetupGroup->addSmallAction(ui->actionReplaceSelection, tr("Replace"), tr("Replaces the selected pages by the pages from the clipboard."));

    // View
    PDFRibbonPage* viewPage = ribbon->addPage(tr("View"));

    PDFRibbonGroup* zoomGroup = viewPage->addGroup(tr("Zoom"));
    zoomGroup->addLargeAction(ui->actionZoom_In, tr("Larger"), tr("Enlarges the previews of the pages."));
    zoomGroup->addLargeAction(ui->actionZoom_Out, tr("Smaller"), tr("Reduces the previews of the pages."));

    PDFRibbonGroup* showGroup = viewPage->addGroup(tr("Show"));
    showGroup->addLargeAction(ui->actionShowDetailsView, tr("Details"), tr("Shows the items as a table with details."));
    showGroup->addLargeAction(ui->actionShow_Document_Title_in_Items, tr("Document Titles"), tr("Shows the titles of the documents instead of the names of the files."));

    PDFRibbonGroup* workspaceGroup = viewPage->addGroup(tr("Work in Progress"));
    workspaceGroup->addLargeAction(ui->actionSaveWorkspace, tr("Save Work"), tr("Saves the list of the files and pages, to continue later."));
    workspaceGroup->addLargeAction(ui->actionOpenWorkspace, tr("Open Work"), tr("Opens the saved list of the files and pages."));

    PDFRibbonGroup* helpGroup = viewPage->addGroup(tr("Help"));
    helpGroup->addLargeAction(ui->actionAbout, tr("About"), tr("Shows the version of the application, the authors and the licenses."));
    helpGroup->addLargeAction(ui->actionClose, tr("Close"), tr("Closes the window."));

    ribbon->finish();
    ribbon->setCurrentPage(homePage);

    // The ribbon takes the place of the menu bar. It is not a toolbar, because the state
    // of the window restored from the settings can move or remove the toolbars.
    // The menu bar is kept (hidden), its menus and actions are still used.
    QMenuBar* mainMenuBar = menuBar();

    QWidget* menuWidget = new QWidget(this);
    menuWidget->setObjectName("ribbon_menu_widget");

    QVBoxLayout* menuWidgetLayout = new QVBoxLayout(menuWidget);
    menuWidgetLayout->setContentsMargins(0, 0, 0, 0);
    menuWidgetLayout->setSpacing(0);
    menuWidgetLayout->addWidget(mainMenuBar);
    menuWidgetLayout->addWidget(ribbon);
    mainMenuBar->hide();

    layout()->setMenuBar(menuWidget);
    hideClassicToolBars();

    for (QAction* action : findChildren<QAction*>())
    {
        addAction(action);
    }
}

QIcon MainWindow::getRibbonIcon(const QString& fileName) const
{
    // Icons of the actions are converted for the dark theme with the actions, icons of the ribbon itself here
    QIcon icon(fileName);
    if (pdf::PDFWidgetUtils::isDarkTheme())
    {
        icon = pdf::PDFWidgetUtils::convertIconForDarkTheme(icon, pdf::PDFWidgetUtils::scaleDPI(this, QSize(32, 32)), devicePixelRatioF());
    }
    return icon;
}

void MainWindow::hideClassicToolBars()
{
    // The state of the window restored from the settings can show the toolbars again
    for (QToolBar* toolBar : findChildren<QToolBar*>(Qt::FindDirectChildrenOnly))
    {
        toolBar->hide();
        toolBar->toggleViewAction()->setVisible(false);
    }
}

QMenu* MainWindow::createPopupMenu()
{
    // The menu with the toolbars is not offered, the toolbars are replaced by the ribbon
    return nullptr;
}

void MainWindow::createWorkspaceHelpers(const QList<QAction*>& qualityActions)
{
    const QPalette currentPalette = palette();
    const QColor highlightColor = currentPalette.color(QPalette::Highlight);
    const QColor highlightedTextColor = currentPalette.color(QPalette::HighlightedText);
    const QColor borderColor = currentPalette.color(QPalette::Mid);

    // Bar at the bottom of the window
    QFrame* bottomBar = new QFrame(this);
    bottomBar->setObjectName("bottomBar");
    bottomBar->setStyleSheet(QString("QFrame#bottomBar { border-top: 1px solid %1; }"
                                     "QFrame#bottomBar QPushButton { padding: 6px 14px; }"
                                     "QFrame#bottomBar QPushButton#bottomBarSave { background: %2; color: %3; border: 1px solid %2; border-radius: 3px; font-weight: bold; }"
                                     "QFrame#bottomBar QPushButton#bottomBarSave:disabled { background: transparent; color: %1; border-color: %1; }")
                             .arg(borderColor.name(), highlightColor.name(), highlightedTextColor.name()));

    auto createButton = [this, bottomBar](QAction* action, const QString& text, const QString& toolTip)
    {
        QPushButton* button = new QPushButton(text, bottomBar);
        button->setToolTip(toolTip);
        button->setFocusPolicy(Qt::NoFocus);
        button->setEnabled(action->isEnabled());
        connect(button, &QPushButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::changed, button, [action, button]() { button->setEnabled(action->isEnabled()); });
        return button;
    };

    QPushButton* addFilesButton = createButton(ui->actionAddDocuments, tr("Add files..."), tr("Adds files: PDF, Word, Excel, PowerPoint, images, text."));
    QLabel* hintLabel = new QLabel(tr("You can also drag the files into this window."), bottomBar);
    hintLabel->setEnabled(false);

    m_bottomQualityButton = new QToolButton(bottomBar);
    m_bottomQualityButton->setPopupMode(QToolButton::InstantPopup);
    m_bottomQualityButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_bottomQualityButton->setFocusPolicy(Qt::NoFocus);
    m_bottomQualityButton->setToolTip(tr("Quality of the images in the created PDF documents. A lower quality means a smaller file."));
    QMenu* qualityMenu = new QMenu(m_bottomQualityButton);
    qualityMenu->addActions(qualityActions);
    m_bottomQualityButton->setMenu(qualityMenu);

    QPushButton* splitButton = createButton(ui->actionSplit, tr("Split..."), tr("Divides the pages into more PDF documents."));
    QPushButton* saveButton = createButton(ui->actionUnited_Document, tr("Save as one PDF"), tr("Creates one PDF document from all pages, in the order shown in the window."));
    saveButton->setObjectName("bottomBarSave");

    QHBoxLayout* bottomBarLayout = new QHBoxLayout(bottomBar);
    const int margin = pdf::PDFWidgetUtils::scaleDPI_x(this, 8);
    bottomBarLayout->setContentsMargins(margin, margin, margin, margin);
    bottomBarLayout->setSpacing(margin);
    bottomBarLayout->addWidget(addFilesButton);
    bottomBarLayout->addWidget(hintLabel);
    bottomBarLayout->addStretch(1);
    bottomBarLayout->addWidget(m_bottomQualityButton);
    bottomBarLayout->addWidget(splitButton);
    bottomBarLayout->addWidget(saveButton);
    ui->verticalLayout->addWidget(bottomBar);

    // Hint in the empty window
    m_emptyStateWidget = new QWidget(ui->documentItemsView);
    m_emptyStateWidget->setObjectName("emptyState");

    QLabel* emptyTitleLabel = new QLabel(tr("Drag the files here"), m_emptyStateWidget);
    QFont titleFont = emptyTitleLabel->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.8);
    titleFont.setBold(true);
    emptyTitleLabel->setFont(titleFont);
    emptyTitleLabel->setAlignment(Qt::AlignCenter);

    QLabel* emptyTextLabel = new QLabel(tr("PDF, Word, Excel, PowerPoint, images, text. Then sort the pages and save them as one PDF."), m_emptyStateWidget);
    emptyTextLabel->setAlignment(Qt::AlignCenter);
    emptyTextLabel->setWordWrap(true);

    QLabel* emptyOrLabel = new QLabel(tr("or"), m_emptyStateWidget);
    emptyOrLabel->setAlignment(Qt::AlignCenter);

    QPushButton* browseButton = new QPushButton(tr("Browse..."), m_emptyStateWidget);
    browseButton->setObjectName("emptyStateBrowse");
    browseButton->setStyleSheet(QString("QPushButton#emptyStateBrowse { padding: 8px 28px; background: %1; color: %2; border: 1px solid %1; border-radius: 3px; font-weight: bold; }")
                                .arg(highlightColor.name(), highlightedTextColor.name()));
    connect(browseButton, &QPushButton::clicked, ui->actionAddDocuments, &QAction::trigger);

    QVBoxLayout* emptyStateLayout = new QVBoxLayout(m_emptyStateWidget);
    emptyStateLayout->setSpacing(pdf::PDFWidgetUtils::scaleDPI_y(this, 12));
    emptyStateLayout->addWidget(emptyTitleLabel);
    emptyStateLayout->addWidget(emptyTextLabel);
    emptyStateLayout->addWidget(emptyOrLabel);
    emptyStateLayout->addWidget(browseButton, 0, Qt::AlignHCenter);

    ui->documentItemsView->installEventFilter(this);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &MainWindow::updateEmptyStateWidget);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &MainWindow::updateEmptyStateWidget);
    connect(m_model, &QAbstractItemModel::modelReset, this, &MainWindow::updateEmptyStateWidget);
    connect(m_model, &QAbstractItemModel::layoutChanged, this, &MainWindow::updateEmptyStateWidget);
    updateEmptyStateWidget();
}

void MainWindow::updateEmptyStateWidget()
{
    if (!m_emptyStateWidget)
    {
        return;
    }

    const bool isEmpty = m_model->rowCount(QModelIndex()) == 0;
    if (isEmpty)
    {
        // The hint is in the center of the view
        const QSize viewSize = ui->documentItemsView->size();
        const int width = qMin(viewSize.width() - pdf::PDFWidgetUtils::scaleDPI_x(this, 40), pdf::PDFWidgetUtils::scaleDPI_x(this, 520));
        const int height = m_emptyStateWidget->layout()->totalHeightForWidth(qMax(width, 1));
        const int hintHeight = qMax(height, m_emptyStateWidget->sizeHint().height());
        m_emptyStateWidget->setGeometry((viewSize.width() - width) / 2, qMax(0, (viewSize.height() - hintHeight) / 2), qMax(width, 1), hintHeight);
        m_emptyStateWidget->raise();
    }

    m_emptyStateWidget->setVisible(isEmpty && !ui->documentItemsView->isHidden());
}

void MainWindow::updateQualityButton()
{
    if (!m_qualityButton)
    {
        return;
    }

    QString name;
    switch (m_settings.quality)
    {
        case QualityOriginal:
            name = tr("Original");
            break;
        case QualityHigh:
            name = tr("High");
            break;
        case QualityMedium:
            name = tr("Medium");
            break;
        case QualityLow:
            name = tr("Low");
            break;
    }

    m_qualityButton->setText(tr("Quality:\n%1").arg(name));

    if (m_bottomQualityButton)
    {
        m_bottomQualityButton->setText(tr("Quality: %1").arg(name));
    }
}

void MainWindow::on_actionClose_triggered()
{
    close();
}

void MainWindow::on_actionAddDocuments_triggered()
{
    QStringList imageSuffixes;
    for (const QByteArray& format : QImageReader::supportedImageFormats())
    {
        imageSuffixes << QString::fromLatin1(format).toLower();
    }

    const QStringList documentSuffixes = DocumentConverter::getConvertibleSuffixes();
    const QString allFilter = tr("All supported files (*.pdf *.%1 *.%2)").arg(documentSuffixes.join(" *."), imageSuffixes.join(" *."));
    const QString pdfFilter = tr("PDF document (*.pdf)");
    const QString documentFilter = tr("Office documents and text (*.%1)").arg(documentSuffixes.join(" *."));
    const QString imageFilter = tr("Images (*.%1)").arg(imageSuffixes.join(" *."));

    QStringList fileNames = QFileDialog::getOpenFileNames(this, tr("Select files"), m_settings.directory, QStringList({ allFilter, pdfFilter, documentFilter, imageFilter }).join(";;"));
    addFiles(fileNames);
}

void MainWindow::addFiles(const QStringList& fileNames)
{
    addSourceFiles(fileNames, m_model->rowCount(QModelIndex()));
}

/// Document read (and converted, if it is an office document) in the background
struct SourceDocumentLoadResult
{
    QString fileName;               ///< File, which was read (the converted PDF for office documents)
    pdf::PDFDocument document;
    pdf::PDFDocumentReader::Result result = pdf::PDFDocumentReader::Result::Failed;
    QString errorMessage;
    bool isPasswordRequired = false;
};

static SourceDocumentLoadResult loadSourceDocument(const QString& fileName)
{
    SourceDocumentLoadResult loadResult;
    loadResult.fileName = fileName;

    if (DocumentConverter::isConvertible(QFileInfo(fileName).suffix()))
    {
        QString conversionError;
        const QString convertedFileName = DocumentConverter::convertToPdf(fileName, &conversionError);
        if (convertedFileName.isEmpty())
        {
            loadResult.errorMessage = conversionError;
            return loadResult;
        }
        loadResult.fileName = convertedFileName;
    }

    // The password can be asked only in the main thread, the document is read again there
    bool isPasswordRequired = false;
    auto queryPassword = [&isPasswordRequired](bool* ok)
    {
        *ok = false;
        isPasswordRequired = true;
        return QString();
    };

    pdf::PDFDocumentReader reader(nullptr, queryPassword, true, false);
    loadResult.document = reader.readFromFile(loadResult.fileName);
    loadResult.result = reader.getReadingResult();
    loadResult.errorMessage = reader.getErrorMessage();
    loadResult.isPasswordRequired = isPasswordRequired;
    return loadResult;
}

bool MainWindow::confirmProtectedDocument(const QString& fileName)
{
    QMessageBox messageBox(QMessageBox::Question, tr("Protected Document"),
                           tr("The document '%1' is protected: its author does not permit to assemble or to change its pages.\n\nDo you want to add it anyway?").arg(fileName),
                           QMessageBox::NoButton, this);
    QPushButton* addButton = messageBox.addButton(tr("Add Anyway"), QMessageBox::AcceptRole);
    messageBox.addButton(tr("Do Not Add"), QMessageBox::RejectRole);
    messageBox.exec();
    return messageBox.clickedButton() == addButton;
}

int MainWindow::addSourceFiles(const QStringList& fileNames, int insertRow, const std::vector<pdf::PDFInteger>& pages)
{
    if (m_isExporting || fileNames.isEmpty())
    {
        return 0;
    }

    if (m_isAddingFiles)
    {
        // Files sent while other files are being loaded (for example by another start
        // of the application) are added after them, at the end of the workspace
        QTimer::singleShot(300, this, [this, fileNames]() { addSourceFiles(fileNames, m_model->rowCount(QModelIndex())); });
        return 0;
    }
    pdf::PDFTemporaryValueChange addingGuard(&m_isAddingFiles, true);

    insertRow = qBound(0, insertRow, m_model->rowCount(QModelIndex()));

    // The window shows, which file is being read; the main window stays responsive
    QProgressDialog progressDialog(tr("Loading the files..."), tr("Stop"), 0, int(fileNames.size()), this);
    progressDialog.setWindowTitle(tr("Add Files"));
    progressDialog.setWindowModality(Qt::WindowModal);
    progressDialog.setMinimumDuration(0);
    progressDialog.setAutoClose(false);
    progressDialog.setAutoReset(false);
    progressDialog.setMinimumWidth(pdf::PDFWidgetUtils::scaleDPI_x(this, 420));
    progressDialog.setValue(0);

    QStringList failures;
    int insertedCount = 0;
    int processedCount = 0;

    // Office documents are converted first, all together: the office application
    // is started only once for all of them (the start takes most of the time)
    std::map<QString, std::pair<QString, QString>> conversions;
    QStringList convertibleFileNames;
    for (const QString& fileName : fileNames)
    {
        if (DocumentConverter::isConvertible(QFileInfo(fileName).suffix()) && QFileInfo::exists(fileName) && !convertibleFileNames.contains(fileName))
        {
            convertibleFileNames << fileName;
        }
    }

    if (!convertibleFileNames.isEmpty())
    {
        progressDialog.setLabelText(tr("Converting %1 document(s) to PDF...\nThe office program is being started, this can take some seconds.").arg(convertibleFileNames.size()));
        progressDialog.setRange(0, 0);
        QApplication::processEvents();
        QApplication::setOverrideCursor(Qt::WaitCursor);

        using ConversionResult = std::pair<QStringList, QStringList>;
        QFutureWatcher<ConversionResult> watcher;
        QEventLoop eventLoop;
        connect(&watcher, &QFutureWatcher<ConversionResult>::finished, &eventLoop, &QEventLoop::quit);
        connect(&progressDialog, &QProgressDialog::canceled, &eventLoop, &QEventLoop::quit);
        watcher.setFuture(QtConcurrent::run([convertibleFileNames]()
        {
            QStringList errorMessages;
            QStringList outputFileNames = DocumentConverter::convertToPdf(convertibleFileNames, &errorMessages);
            return ConversionResult(outputFileNames, errorMessages);
        }));
        if (!watcher.isFinished())
        {
            eventLoop.exec();
        }

        // If the user has stopped the loading, the conversion is left to finish
        // in the background and its result is not used
        if (watcher.isFinished())
        {
            const ConversionResult conversionResult = watcher.result();
            for (qsizetype i = 0; i < convertibleFileNames.size(); ++i)
            {
                conversions[convertibleFileNames[i]] = { conversionResult.first.value(i), conversionResult.second.value(i) };
            }
        }

        QApplication::restoreOverrideCursor();
        progressDialog.setRange(0, int(fileNames.size()));
    }

    for (const QString& fileName : fileNames)
    {
        if (progressDialog.wasCanceled())
        {
            break;
        }

        const QFileInfo fileInfo(fileName);
        const QString suffix = fileInfo.suffix().toLower();
        const bool isConvertible = DocumentConverter::isConvertible(suffix);

        progressDialog.setLabelText(tr("Loading the file %1 of %2:\n%3").arg(processedCount + 1).arg(fileNames.size()).arg(fileInfo.fileName()));
        progressDialog.setValue(processedCount);
        QApplication::processEvents();
        ++processedCount;

        if (!fileInfo.exists())
        {
            failures << tr("%1 - the file does not exist.").arg(fileInfo.fileName());
            continue;
        }

        if (suffix != QLatin1String("pdf") && !isConvertible)
        {
            // Images are inserted directly
            if (m_model->insertImage(fileName, insertRow) != -1)
            {
                m_settings.directory = fileInfo.absolutePath();
                addRecentSourceFile(fileName);
                ++insertRow;
                ++insertedCount;
            }
            else
            {
                failures << tr("%1 - the file is not a supported document or image.").arg(fileInfo.fileName());
            }
            continue;
        }

        // Office document is read from its converted copy
        QString documentFileName = fileName;
        if (isConvertible)
        {
            const std::pair<QString, QString>& conversion = conversions[fileName];
            if (conversion.first.isEmpty())
            {
                failures << tr("%1 - %2").arg(fileInfo.fileName(), conversion.second.isEmpty() ? tr("the file cannot be converted to PDF.") : conversion.second);
                continue;
            }
            documentFileName = conversion.first;
        }

        QApplication::setOverrideCursor(Qt::WaitCursor);

        // The document is read in the background, the window is repainted meanwhile
        QFutureWatcher<SourceDocumentLoadResult> watcher;
        QEventLoop eventLoop;
        connect(&watcher, &QFutureWatcher<SourceDocumentLoadResult>::finished, &eventLoop, &QEventLoop::quit);
        connect(&progressDialog, &QProgressDialog::canceled, &eventLoop, &QEventLoop::quit);
        watcher.setFuture(QtConcurrent::run(loadSourceDocument, documentFileName));
        if (!watcher.isFinished())
        {
            eventLoop.exec();
        }

        QApplication::restoreOverrideCursor();

        if (!watcher.isFinished())
        {
            // The loading was stopped by the user: the file is left to be read
            // in the background and it is not added
            --processedCount;
            break;
        }
        SourceDocumentLoadResult loadResult = watcher.result();

        if (loadResult.isPasswordRequired && loadResult.result != pdf::PDFDocumentReader::Result::OK)
        {
            // Document protected by a password, the user is asked for it
            auto queryPassword = [this, &fileInfo](bool* ok)
            {
                *ok = false;
                return QInputDialog::getText(this, tr("Encrypted document"), tr("Enter password to access document '%1'").arg(fileInfo.fileName()), QLineEdit::Password, QString(), ok);
            };

            pdf::PDFDocumentReader reader(nullptr, queryPassword, true, false);
            loadResult.document = reader.readFromFile(loadResult.fileName);
            loadResult.result = reader.getReadingResult();
            loadResult.errorMessage = reader.getErrorMessage();
        }

        if (loadResult.result == pdf::PDFDocumentReader::Result::Cancelled)
        {
            failures << tr("%1 - the password was not entered.").arg(fileInfo.fileName());
            continue;
        }

        if (loadResult.result != pdf::PDFDocumentReader::Result::OK)
        {
            const QString reason = loadResult.errorMessage.isEmpty() ? tr("the file cannot be read.") : loadResult.errorMessage;
            failures << tr("%1 - %2").arg(fileInfo.fileName(), reason);
            continue;
        }

        const pdf::PDFSecurityHandler* securityHandler = loadResult.document.getStorage().getSecurityHandler();
        if (!securityHandler->isAllowed(pdf::PDFSecurityHandler::Permission::Assemble) &&
            !securityHandler->isAllowed(pdf::PDFSecurityHandler::Permission::Modify))
        {
            // The user decides, whether the protected document is added
            if (!confirmProtectedDocument(fileInfo.fileName()))
            {
                failures << tr("%1 - the document is protected and you chose not to add it.").arg(fileInfo.fileName());
                continue;
            }
        }

        if (loadResult.document.getCatalog()->getPageCount() == 0)
        {
            failures << tr("%1 - the document has no pages.").arg(fileInfo.fileName());
            continue;
        }

        if (m_model->insertDocument(loadResult.fileName, qMove(loadResult.document), insertRow, pages) == -1)
        {
            failures << tr("%1 - the document cannot be added.").arg(fileInfo.fileName());
            continue;
        }

        m_settings.directory = fileInfo.absolutePath();
        if (!loadResult.fileName.startsWith(QDir::tempPath()))
        {
            // Converted documents are temporary files, they are not offered as recent files
            addRecentSourceFile(fileName);
        }

        ++insertRow;
        ++insertedCount;
    }

    const bool wasCanceled = progressDialog.wasCanceled();
    progressDialog.close();
    updateActions();

    const int notProcessedCount = int(fileNames.size()) - processedCount;
    if (!failures.isEmpty() || wasCanceled)
    {
        QString message = tr("Files added: %1 of %2.").arg(insertedCount).arg(fileNames.size());
        if (!failures.isEmpty())
        {
            message += QString("\n\n") + tr("These files were not added:") + QString("\n") + failures.join(QChar('\n'));
        }
        if (wasCanceled && notProcessedCount > 0)
        {
            message += QString("\n\n") + tr("The loading was stopped, %1 file(s) were not read.").arg(notProcessedCount);
        }
        QMessageBox::warning(this, tr("Add Files"), message);
    }
    else if (insertedCount > 0)
    {
        statusBar()->showMessage(tr("Files added: %1.").arg(insertedCount), 4000);
    }

    return insertedCount;
}

void MainWindow::onMappedActionTriggered(int actionId)
{
    performOperation(static_cast<Operation>(actionId));
}

void MainWindow::onPreviewUpdated()
{
    if (ui->documentItemsView && ui->documentItemsView->viewport())
    {
        ui->documentItemsView->viewport()->update();
    }
}

void MainWindow::onWorkspaceCustomContextMenuRequested(const QPoint& point)
{
    QWidget* sourceWidget = qobject_cast<QWidget*>(sender());
    if (QAbstractScrollArea* scrollArea = qobject_cast<QAbstractScrollArea*>(sourceWidget))
    {
        sourceWidget = scrollArea->viewport();
    }
    QWidget* viewport = sourceWidget ? sourceWidget : ui->documentItemsView->viewport();

    QMenu* contextMenu = new QMenu(this);
    contextMenu->addAction(ui->actionCut);
    contextMenu->addAction(ui->actionCopy);
    contextMenu->addAction(ui->actionPaste);
    contextMenu->addSeparator();
    contextMenu->addAction(ui->actionRotate_Left);
    contextMenu->addAction(ui->actionRotate_Right);
    contextMenu->addAction(ui->actionResetRotation);
    QMenu* selectMenu = contextMenu->addMenu(tr("Select"));
    selectMenu->addAction(ui->actionSelect_All);
    selectMenu->addAction(ui->actionSelectPageRange);
    selectMenu->addAction(ui->actionSelect_Even);
    selectMenu->addAction(ui->actionSelect_Odd);
    selectMenu->addAction(ui->actionSelect_Landscape);
    selectMenu->addAction(ui->actionSelect_Portrait);
    selectMenu->addAction(ui->actionSelectVisible);
    selectMenu->addAction(ui->actionSelect_None);
    QMenu* regroupMenu = contextMenu->addMenu(tr("Regroup"));
    regroupMenu->addAction(ui->actionRegroup_Even_Odd);
    regroupMenu->addAction(ui->actionRegroup_by_Alternating_Pages);
    regroupMenu->addAction(ui->actionRegroup_by_Alternating_Pages_Reversed_Order);
    regroupMenu->addAction(ui->actionRegroup_by_Page_Pairs);
    regroupMenu->addAction(ui->actionRegroup_by_Outline);
    regroupMenu->addAction(ui->actionRegroup_Reverse);
    contextMenu->addSeparator();
    contextMenu->addAction(ui->actionGroup);
    contextMenu->addAction(ui->actionUngroup);
    contextMenu->addAction(ui->actionRenameGroup);
    contextMenu->addAction(ui->actionCropPages);
    contextMenu->addSeparator();
    contextMenu->addAction(ui->actionSortByFileName);
    contextMenu->addAction(ui->actionReverseOrder);
    contextMenu->addSeparator();
    contextMenu->addAction(ui->actionSplit);
    contextMenu->addSeparator();
    contextMenu->addAction(ui->actionProperties);

    contextMenu->exec(viewport->mapToGlobal(point));
}

void MainWindow::updateActions()
{
    const QString undoLabel = m_model->getUndoActionLabel();
    const QString redoLabel = m_model->getRedoActionLabel();
    ui->actionUndo->setText(undoLabel.isEmpty() ? tr("&Undo") : tr("&Undo %1").arg(undoLabel));
    ui->actionRedo->setText(redoLabel.isEmpty() ? tr("&Redo") : tr("&Redo %1").arg(redoLabel));
    ui->actionUndo->setToolTip(undoLabel.isEmpty() ? tr("Undo") : tr("Undo %1").arg(undoLabel));
    ui->actionRedo->setToolTip(redoLabel.isEmpty() ? tr("Redo") : tr("Redo %1").arg(redoLabel));

    QList<QAction*> actions = findChildren<QAction*>();
    for (QAction* action : actions)
    {
        QVariant actionData = action->data();
        if (actionData.isValid())
        {
            action->setEnabled(canPerformOperation(static_cast<Operation>(actionData.toInt())));
        }
    }
}

void MainWindow::onExportProgressStarted(pdf::ProgressStartupInfo info)
{
    if (!m_isExporting)
    {
        return;
    }

    m_exportProgressLabel->setText(info.text.isEmpty() ? tr("Exporting...") : info.text);
    m_exportProgressBar->setValue(0);
    m_exportProgressLabel->show();
    m_exportProgressBar->show();
}

void MainWindow::onExportProgressStep(int percentage)
{
    if (!m_isExporting)
    {
        return;
    }

    if (m_isChangingExportProgressStep)
    {
        return;
    }

    pdf::PDFTemporaryValueChange guard(&m_isChangingExportProgressStep, true);
    m_exportProgressBar->setValue(percentage);
}

void MainWindow::onExportProgressFinished()
{
    if (!m_isExporting)
    {
        return;
    }

    m_exportProgressBar->setValue(100);
    hideExportProgress();
}

void MainWindow::onExportFinished()
{
    if (!m_exportWatcher)
    {
        return;
    }

    const ExportResult result = m_exportWatcher->result();
    m_exportWatcher->deleteLater();
    m_exportWatcher = nullptr;

    setExportInProgress(false);
    hideExportProgress();

    if (!result.success)
    {
        QMessageBox::critical(this, tr("Error"), result.errorMessage);
        return;
    }

    statusBar()->showMessage(tr("%1 document(s) exported.").arg(result.writtenFiles.size()), 5000);

    if (result.writtenFiles.isEmpty())
    {
        return;
    }

    // Result of the saving, the user chooses what to do next
    const bool isSingleFile = result.writtenFiles.size() == 1;
    const QString firstFileName = result.writtenFiles.front();
    const QString directory = QFileInfo(firstFileName).absolutePath();

    QMessageBox messageBox(this);
    messageBox.setIcon(QMessageBox::Information);
    messageBox.setWindowTitle(tr("Saved"));
    if (isSingleFile)
    {
        messageBox.setText(tr("The PDF was saved."));
        messageBox.setInformativeText(QDir::toNativeSeparators(firstFileName));
    }
    else
    {
        messageBox.setText(tr("%1 PDF files were saved.").arg(result.writtenFiles.size()));
        messageBox.setInformativeText(tr("Folder: %1").arg(QDir::toNativeSeparators(directory)));
    }

    QPushButton* openButton = messageBox.addButton(isSingleFile ? tr("Open the PDF and Close") : tr("Open the Folder and Close"), QMessageBox::AcceptRole);
    QPushButton* closeButton = messageBox.addButton(tr("Close PDF Tools"), QMessageBox::DestructiveRole);
    QPushButton* continueButton = messageBox.addButton(tr("Continue Here"), QMessageBox::RejectRole);
    messageBox.setDefaultButton(openButton);
    messageBox.setEscapeButton(continueButton);
    messageBox.exec();

    if (messageBox.clickedButton() == openButton)
    {
        QDesktopServices::openUrl(QUrl::fromLocalFile(isSingleFile ? firstFileName : directory));
        close();
    }
    else if (messageBox.clickedButton() == closeButton)
    {
        close();
    }
}

void MainWindow::onClearRecentTriggered()
{
    m_settings.recentSourceFiles.clear();
    m_settings.recentWorkspaceFiles.clear();
    m_settings.recentDirectories.clear();
    saveSettings();
    updateRecentMenu();
}

void MainWindow::onRecentSourceFileTriggered()
{
    QAction* action = qobject_cast<QAction*>(sender());
    if (!action)
    {
        return;
    }

    const QString fileName = action->data().toString();
    QFileInfo fileInfo(fileName);
    if (!fileInfo.exists())
    {
        QMessageBox::warning(this, tr("Recent File"), tr("File '%1' no longer exists.").arg(fileName));
        m_settings.recentSourceFiles.removeAll(fileName);
        m_settings.recentSourceFiles.removeAll(MainWindowRecentHelper::normalizedPath(fileName));
        saveSettings();
        updateRecentMenu();
        return;
    }

    const QString suffix = fileInfo.suffix().toLower();
    if (suffix == QLatin1String("pdf") || DocumentConverter::isConvertible(suffix))
    {
        insertDocument(fileName, QModelIndex());
        return;
    }

    const QList<QByteArray> supportedFormats = QImageReader::supportedImageFormats();
    if (supportedFormats.contains(suffix.toLatin1()))
    {
        if (m_model->insertImage(fileName, QModelIndex()) != -1)
        {
            m_settings.directory = fileInfo.absolutePath();
            addRecentSourceFile(fileName);
        }
        return;
    }

    QMessageBox::warning(this, tr("Recent File"), tr("File '%1' is not a supported PDF or image file.").arg(fileName));
}

void MainWindow::onRecentWorkspaceFileTriggered()
{
    QAction* action = qobject_cast<QAction*>(sender());
    if (!action)
    {
        return;
    }

    const QString fileName = action->data().toString();
    if (!QFileInfo::exists(fileName))
    {
        QMessageBox::warning(this, tr("Recent Workspace"), tr("Workspace '%1' no longer exists.").arg(fileName));
        m_settings.recentWorkspaceFiles.removeAll(fileName);
        m_settings.recentWorkspaceFiles.removeAll(MainWindowRecentHelper::normalizedPath(fileName));
        saveSettings();
        updateRecentMenu();
        return;
    }

    openWorkspaceFile(fileName);
}

void MainWindow::onRecentDirectoryTriggered()
{
    QAction* action = qobject_cast<QAction*>(sender());
    if (!action)
    {
        return;
    }

    const QString directory = action->data().toString();
    if (!QDir(directory).exists())
    {
        QMessageBox::warning(this, tr("Recent Folder"), tr("Folder '%1' no longer exists.").arg(directory));
        m_settings.recentDirectories.removeAll(directory);
        m_settings.recentDirectories.removeAll(MainWindowRecentHelper::normalizedPath(directory));
        saveSettings();
        updateRecentMenu();
        return;
    }

    m_settings.directory = directory;
    addRecentDirectory(directory);
    statusBar()->showMessage(tr("Current folder set to '%1'.").arg(QDir::toNativeSeparators(directory)), 3000);
}

void MainWindow::loadSettings()
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QCoreApplication::organizationName(), QCoreApplication::applicationName());
    settings.beginGroup("MainWindow");
    QByteArray geometry = settings.value("geometry", QByteArray()).toByteArray();
    if (geometry.isEmpty())
    {
        QRect availableGeometry = QApplication::primaryScreen()->availableGeometry();
        // The window is wide enough for the whole ribbon, if the screen allows it
        const int width = qMin(availableGeometry.width(), qMax(availableGeometry.width() * 3 / 4, pdf::PDFWidgetUtils::scaleDPI_x(this, 1280)));
        const int height = availableGeometry.height() * 3 / 4;
        QRect windowRect(0, 0, width, height);
        windowRect = windowRect.translated(availableGeometry.center() - windowRect.center());
        setGeometry(windowRect);
    }
    else
    {
        restoreGeometry(geometry);
    }

    QByteArray state = settings.value("windowState", QByteArray()).toByteArray();
    if (!state.isEmpty())
    {
        restoreState(state);
    }
    settings.endGroup();

    settings.beginGroup("Settings");
    m_settings.directory = settings.value("directory").toString();
    m_settings.quality = Quality(qBound(int(QualityOriginal), settings.value("quality", int(QualityOriginal)).toInt(), int(QualityLow)));
    settings.endGroup();

    settings.beginGroup("Recent");
    m_settings.recentSourceFiles = settings.value("sourceFiles").toStringList();
    m_settings.recentWorkspaceFiles = settings.value("workspaceFiles").toStringList();
    m_settings.recentDirectories = settings.value("directories").toStringList();
    settings.endGroup();
}

void MainWindow::saveSettings()
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QCoreApplication::organizationName(), QCoreApplication::applicationName());
    settings.beginGroup("MainWindow");
    settings.setValue("geometry", saveGeometry());
    settings.setValue("windowState", saveState());
    settings.endGroup();

    settings.beginGroup("Settings");
    settings.setValue("directory", m_settings.directory);
    settings.setValue("quality", int(m_settings.quality));
    settings.endGroup();

    settings.beginGroup("Recent");
    settings.setValue("sourceFiles", m_settings.recentSourceFiles);
    settings.setValue("workspaceFiles", m_settings.recentWorkspaceFiles);
    settings.setValue("directories", m_settings.recentDirectories);
    settings.endGroup();
}

bool MainWindow::openWorkspaceFile(const QString& fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly))
    {
        QMessageBox::critical(this, tr("Error"), tr("Cannot open workspace file '%1'.").arg(fileName));
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
    {
        QMessageBox::critical(this, tr("Error"), tr("Cannot parse workspace JSON: %1").arg(parseError.errorString()));
        return false;
    }

    QString errorMessage;
    if (!loadProjectJson(document.object(), &errorMessage))
    {
        QMessageBox::critical(this, tr("Error"), errorMessage);
        return false;
    }

    m_settings.directory = QFileInfo(fileName).absolutePath();
    addRecentWorkspaceFile(fileName);
    return true;
}

void MainWindow::addRecentSourceFile(const QString& fileName)
{
    MainWindowRecentHelper::addPath(&m_settings.recentSourceFiles, fileName);
    addRecentDirectory(QFileInfo(fileName).absolutePath());
}

void MainWindow::addRecentWorkspaceFile(const QString& fileName)
{
    MainWindowRecentHelper::addPath(&m_settings.recentWorkspaceFiles, fileName);
    addRecentDirectory(QFileInfo(fileName).absolutePath());
}

void MainWindow::addRecentDirectory(const QString& directory)
{
    MainWindowRecentHelper::addPath(&m_settings.recentDirectories, directory);
    saveSettings();
    updateRecentMenu();
}

void MainWindow::updateRecentMenu()
{
    if (!m_recentMenu)
    {
        return;
    }

    m_recentMenu->clear();
    bool hasItems = false;

    addRecentMenuSection(tr("Source Files"), m_settings.recentSourceFiles, &MainWindow::onRecentSourceFileTriggered, &hasItems);
    addRecentMenuSection(tr("Workspaces"), m_settings.recentWorkspaceFiles, &MainWindow::onRecentWorkspaceFileTriggered, &hasItems);
    addRecentMenuSection(tr("Folders"), m_settings.recentDirectories, &MainWindow::onRecentDirectoryTriggered, &hasItems);

    if (!hasItems)
    {
        QAction* emptyAction = m_recentMenu->addAction(tr("No Recent Items"));
        emptyAction->setEnabled(false);
    }

    m_recentMenu->addSeparator();
    ui->actionClearRecent->setEnabled(hasItems);
    m_recentMenu->addAction(ui->actionClearRecent);
}

void MainWindow::addRecentMenuSection(const QString& title, const QStringList& paths, void (MainWindow::*slot)(), bool* hasItems)
{
    if (paths.isEmpty())
    {
        return;
    }

    if (*hasItems)
    {
        m_recentMenu->addSeparator();
    }

    QAction* titleAction = m_recentMenu->addAction(title);
    titleAction->setEnabled(false);
    for (const QString& path : paths)
    {
        QAction* action = m_recentMenu->addAction(MainWindowRecentHelper::actionText(path));
        action->setData(path);
        action->setToolTip(QDir::toNativeSeparators(path));
        connect(action, &QAction::triggered, this, slot);
    }
    *hasItems = true;
}

QModelIndexList MainWindow::getSelectedRows() const
{
    QModelIndexList selection = ui->documentItemsView->selectionModel()->selectedRows();
    if (selection.isEmpty())
    {
        selection = ui->documentItemsView->selectionModel()->selection().indexes();
    }

    std::sort(selection.begin(), selection.end(), [](const QModelIndex& left, const QModelIndex& right)
    {
        return left.row() < right.row();
    });

    QModelIndexList rows;
    int previousRow = -1;
    for (const QModelIndex& index : selection)
    {
        const QModelIndex sourceIndex = m_filterModel->mapToSource(index);
        if (sourceIndex.isValid() && sourceIndex.row() != previousRow)
        {
            rows << m_model->index(sourceIndex.row(), 0, QModelIndex());
            previousRow = sourceIndex.row();
        }
    }
    return rows;
}

QModelIndexList MainWindow::getSelectedRowsOrAll() const
{
    QModelIndexList rows = getSelectedRows();
    if (!rows.isEmpty())
    {
        return rows;
    }

    rows.reserve(m_model->rowCount(QModelIndex()));
    for (int row = 0; row < m_model->rowCount(QModelIndex()); ++row)
    {
        rows << m_model->index(row, 0, QModelIndex());
    }
    return rows;
}

QModelIndexList MainWindow::getSelectedRowsForOrdering() const
{
    QModelIndexList selection = getSelectedRows();
    if (selection.size() < 2)
    {
        selection.clear();
    }
    return selection;
}

QModelIndexList MainWindow::getVisibleRows() const
{
    QModelIndexList rows;
    rows.reserve(m_filterModel->rowCount(QModelIndex()));
    for (int row = 0; row < m_filterModel->rowCount(QModelIndex()); ++row)
    {
        const QModelIndex sourceIndex = m_filterModel->mapToSource(m_filterModel->index(row, 0, QModelIndex()));
        if (sourceIndex.isValid())
        {
            rows << m_model->index(sourceIndex.row(), 0, QModelIndex());
        }
    }
    return rows;
}

void MainWindow::selectSourceSelection(const QItemSelection& selection, bool addToExisting)
{
    QItemSelection proxySelection;
    std::vector<int> rows;
    const QModelIndexList indexes = selection.indexes();
    rows.reserve(indexes.size());
    for (const QModelIndex& index : indexes)
    {
        if (index.isValid())
        {
            rows.push_back(index.row());
        }
    }

    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    if (rows.empty())
    {
        if (!addToExisting)
        {
            ui->documentItemsView->clearSelection();
        }
        return;
    }

    for (int row : rows)
    {
        const QModelIndex proxyIndex = m_filterModel->mapFromSource(m_model->index(row, 0, QModelIndex()));
        if (proxyIndex.isValid())
        {
            proxySelection.select(proxyIndex, proxyIndex);
        }
    }

    const QItemSelectionModel::SelectionFlags flags = (addToExisting ? QItemSelectionModel::Select : QItemSelectionModel::ClearAndSelect) | QItemSelectionModel::Rows;
    ui->documentItemsView->selectionModel()->select(proxySelection, flags);
}

void MainWindow::setDetailsViewVisible(bool visible)
{
    ui->documentItemsView->setVisible(!visible);
    m_detailsView->setVisible(visible);
    if (visible)
    {
        m_detailsView->resizeColumnsToContents();
    }
    else
    {
        m_previewRenderer->setView(ui->documentItemsView);
        ui->documentItemsView->doItemsLayout();
    }
}

void MainWindow::showItemProperties()
{
    const QModelIndexList selection = getSelectedRows();
    if (selection.isEmpty())
    {
        return;
    }

    const PageGroupItem* item = m_model->getItem(selection.front());
    if (!item)
    {
        return;
    }

    ItemPropertiesDialog dialog(m_model, selection.front(), this);
    if (dialog.exec() == QDialog::Accepted && dialog.isImageDisplayNameEditable())
    {
        m_model->setImageDisplayName(dialog.getEditableImageIndex(), dialog.getImageDisplayName());
    }
}

void MainWindow::cropPages()
{
    const QModelIndexList selection = getSelectedRows();
    if (selection.isEmpty())
    {
        return;
    }

    const PageGroupItem* item = m_model->getItem(selection.front());
    if (!item || item->groups.empty())
    {
        return;
    }

    const QSizeF referenceSize = PageItemModel::getCroppedPageDimensionsMM(item->groups.front());
    CropPagesDialog dialog(referenceSize, this);
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }

    m_model->cropItems(selection, dialog.getCropMarginsMM(), dialog.isApplyToSameSource());
    QPixmapCache::clear();
}

void MainWindow::updateSearchFilter()
{
    m_filterModel->setFilterText(m_searchEdit->text());
    updateSearchResultLabel();
    updateActions();
}

void MainWindow::updateSearchResultLabel()
{
    const int visibleCount = m_filterModel->rowCount(QModelIndex());
    const int totalCount = m_model->rowCount(QModelIndex());
    if (m_filterModel->isFiltering())
    {
        m_searchResultLabel->setText(tr("%1 of %2").arg(visibleCount).arg(totalCount));
    }
    else
    {
        m_searchResultLabel->setText(tr("%1 items").arg(totalCount));
    }
    ui->actionClearSearch->setEnabled(m_filterModel->isFiltering());
}

bool MainWindow::isWorkspaceExternalDrop(const QMimeData* mimeData) const
{
    return mimeData && (mimeData->hasImage() || mimeData->hasUrls()) && !mimeData->hasFormat(PageItemModel::getMimeDataType());
}

bool MainWindow::isWorkspaceInternalDrop(const QMimeData* mimeData) const
{
    return mimeData && mimeData->hasFormat(PageItemModel::getMimeDataType());
}

bool MainWindow::isSupportedWorkspaceDropUrl(const QUrl& url) const
{
    if (!url.isLocalFile())
    {
        return false;
    }

    const QFileInfo fileInfo(url.toLocalFile());
    const QString suffix = fileInfo.suffix().toLower();
    if (suffix == QLatin1String("pdf") || DocumentConverter::isConvertible(suffix))
    {
        return true;
    }

    const QList<QByteArray> supportedImageFormats = QImageReader::supportedImageFormats();
    return supportedImageFormats.contains(suffix.toUtf8());
}

QList<QUrl> MainWindow::getSupportedWorkspaceDropUrls(const QMimeData* mimeData, int* unsupportedCount) const
{
    if (unsupportedCount)
    {
        *unsupportedCount = 0;
    }

    QList<QUrl> supportedUrls;
    if (!mimeData || !mimeData->hasUrls())
    {
        return supportedUrls;
    }

    for (const QUrl& url : mimeData->urls())
    {
        if (isSupportedWorkspaceDropUrl(url))
        {
            supportedUrls << url;
        }
        else if (unsupportedCount)
        {
            ++(*unsupportedCount);
        }
    }
    return supportedUrls;
}

QAbstractItemView* MainWindow::getWorkspaceDropView(QObject* watched) const
{
    if (watched == ui->documentItemsView->viewport())
    {
        return ui->documentItemsView;
    }
    if (watched == m_detailsView->viewport())
    {
        return m_detailsView;
    }
    return nullptr;
}

int MainWindow::getWorkspaceDropInsertProxyRow(QAbstractItemView* view, const QPoint& viewportPosition) const
{
    const int rowCount = m_filterModel->rowCount(QModelIndex());
    if (rowCount <= 0)
    {
        return 0;
    }

    const QModelIndex hoverIndex = view->indexAt(viewportPosition);
    if (!hoverIndex.isValid())
    {
        return rowCount;
    }

    const QRect itemRect = view->visualRect(hoverIndex);
    const bool insertAfter = (view == m_detailsView) ? viewportPosition.y() > itemRect.center().y()
                                                     : viewportPosition.x() > itemRect.center().x();
    return qBound(0, hoverIndex.row() + (insertAfter ? 1 : 0), rowCount);
}

int MainWindow::getWorkspaceDropInsertSourceRow(QAbstractItemView* view, const QPoint& viewportPosition) const
{
    const int insertProxyRow = getWorkspaceDropInsertProxyRow(view, viewportPosition);
    if (insertProxyRow >= m_filterModel->rowCount(QModelIndex()))
    {
        return m_model->rowCount(QModelIndex());
    }

    const QModelIndex proxyIndex = m_filterModel->index(insertProxyRow, 0, QModelIndex());
    const QModelIndex sourceIndex = m_filterModel->mapToSource(proxyIndex);
    return sourceIndex.isValid() ? sourceIndex.row() : m_model->rowCount(QModelIndex());
}

void MainWindow::updateWorkspaceDropFeedback(QAbstractItemView* view, const QPoint& viewportPosition, int insertProxyRow, const QString& message, bool accepted)
{
    QWidget* viewport = view ? view->viewport() : nullptr;
    if (!viewport)
    {
        hideWorkspaceDropFeedback();
        return;
    }

    if (m_dropFeedbackViewport != viewport)
    {
        m_dropFeedbackLabel->setParent(viewport);
        m_dropInsertionMarker->setParent(viewport);
        m_dropFeedbackViewport = viewport;
    }

    const QColor markerColor = accepted ? viewport->palette().color(QPalette::Active, QPalette::Highlight) : QColor(180, 60, 60);
    m_dropInsertionMarker->setStyleSheet(QStringLiteral("background:%1; border:0px;").arg(markerColor.name()));

    if (view == m_detailsView)
    {
        int y = 4;
        if (insertProxyRow < m_filterModel->rowCount(QModelIndex()))
        {
            const QRect itemRect = view->visualRect(m_filterModel->index(insertProxyRow, 0, QModelIndex()));
            y = itemRect.isValid() ? itemRect.top() : viewportPosition.y();
        }
        else if (m_filterModel->rowCount(QModelIndex()) > 0)
        {
            const QRect itemRect = view->visualRect(m_filterModel->index(m_filterModel->rowCount(QModelIndex()) - 1, 0, QModelIndex()));
            y = itemRect.isValid() ? itemRect.bottom() + 1 : viewportPosition.y();
        }
        m_dropInsertionMarker->setGeometry(4, qMax(2, y - 1), qMax(20, viewport->width() - 8), 3);
    }
    else
    {
        QRect markerRect(4, 4, 3, qMax(20, viewport->height() - 8));
        if (m_filterModel->rowCount(QModelIndex()) > 0)
        {
            if (insertProxyRow < m_filterModel->rowCount(QModelIndex()))
            {
                const QRect itemRect = view->visualRect(m_filterModel->index(insertProxyRow, 0, QModelIndex()));
                if (itemRect.isValid())
                {
                    markerRect = QRect(itemRect.left() - 2, itemRect.top(), 3, itemRect.height());
                }
            }
            else
            {
                const QRect itemRect = view->visualRect(m_filterModel->index(m_filterModel->rowCount(QModelIndex()) - 1, 0, QModelIndex()));
                if (itemRect.isValid())
                {
                    markerRect = QRect(itemRect.right() + 2, itemRect.top(), 3, itemRect.height());
                }
            }
        }
        m_dropInsertionMarker->setGeometry(markerRect);
    }
    m_dropInsertionMarker->show();
    m_dropInsertionMarker->raise();

    m_dropFeedbackLabel->setText(message);
    m_dropFeedbackLabel->setStyleSheet(QStringLiteral("QLabel { background: rgba(30, 30, 30, 210); color: white; border-radius: 4px; padding: 6px 10px; }"));
    m_dropFeedbackLabel->adjustSize();
    const QSize labelSize = m_dropFeedbackLabel->sizeHint();
    const int x = qBound(8, viewportPosition.x() - labelSize.width() / 2, qMax(8, viewport->width() - labelSize.width() - 8));
    const int y = qBound(8, viewportPosition.y() - labelSize.height() - 14, qMax(8, viewport->height() - labelSize.height() - 8));
    m_dropFeedbackLabel->setGeometry(QRect(QPoint(x, y), labelSize));
    m_dropFeedbackLabel->show();
    m_dropFeedbackLabel->raise();
}

void MainWindow::hideWorkspaceDropFeedback()
{
    m_dropFeedbackLabel->hide();
    m_dropInsertionMarker->hide();
}

bool MainWindow::dropWorkspaceExternalMimeData(const QMimeData* mimeData, int insertSourceRow)
{
    if (m_isExporting)
    {
        return false;
    }

    if (!mimeData)
    {
        return false;
    }

    insertSourceRow = qBound(0, insertSourceRow, m_model->rowCount(QModelIndex()));

    bool inserted = false;
    if (mimeData->hasImage())
    {
        QImage image = mimeData->imageData().value<QImage>();
        if (!image.isNull() && m_model->insertImage(image, insertSourceRow) != -1)
        {
            inserted = true;
            ++insertSourceRow;
        }
    }

    int unsupportedCount = 0;
    const QList<QUrl> urls = getSupportedWorkspaceDropUrls(mimeData, &unsupportedCount);
    QStringList fileNames;
    for (const QUrl& url : urls)
    {
        fileNames << url.toLocalFile();
    }

    if (!fileNames.isEmpty())
    {
        // The files are loaded after the drop is finished (a window opened during
        // the drop would block the application, from which the files were dragged)
        QTimer::singleShot(0, this, [this, fileNames, insertSourceRow]() { addSourceFiles(fileNames, insertSourceRow); });
        inserted = true;
    }

    if (unsupportedCount > 0)
    {
        statusBar()->showMessage(tr("%1 unsupported file(s) skipped.").arg(unsupportedCount), 3000);
    }
    return inserted;
}

bool MainWindow::dropWorkspaceInternalMimeData(const QMimeData* mimeData, int insertSourceRow)
{
    if (m_isExporting)
    {
        return false;
    }

    insertSourceRow = qBound(0, insertSourceRow, m_model->rowCount(QModelIndex()));
    return m_model->canDropMimeData(mimeData, Qt::MoveAction, insertSourceRow, 0, QModelIndex()) &&
           m_model->dropMimeData(mimeData, Qt::MoveAction, insertSourceRow, 0, QModelIndex());
}

bool MainWindow::insertDocument(const QString& fileName, const QModelIndex& insertIndex)
{
    return insertDocument(fileName, insertIndex, {});
}

bool MainWindow::insertDocument(const QString& fileName, int insertRow, const std::vector<pdf::PDFInteger>& pages)
{
    return addSourceFiles({ fileName }, insertRow, pages) == 1;
}

bool MainWindow::insertDocument(const QString& fileName, const QModelIndex& insertIndex, const std::vector<pdf::PDFInteger>& pages)
{
    const int insertRow = insertIndex.isValid() ? insertIndex.row() + 1 : m_model->rowCount(QModelIndex());
    const bool isDocumentInserted = insertDocument(fileName, insertRow, pages);
    updateActions();
    return isDocumentInserted;
}

void MainWindow::setExportInProgress(bool inProgress)
{
    if (m_isExporting == inProgress)
    {
        updateActions();
        return;
    }

    if (inProgress)
    {
        m_wasEnabledBeforeExport = isEnabled();
        m_isExporting = true;
        setEnabled(false);
    }
    else
    {
        m_isExporting = false;
        setEnabled(m_wasEnabledBeforeExport);
    }

    updateActions();
}

void MainWindow::hideExportProgress()
{
    m_exportProgressLabel->hide();
    m_exportProgressBar->hide();
    m_exportProgressBar->setValue(0);
}

bool MainWindow::canPerformOperation(Operation operation) const
{
    if (!isEnabled() || m_isExporting)
    {
        return false;
    }

    QModelIndexList selection = getSelectedRows();
    const bool isSelected = !selection.isEmpty();
    const bool isMultiSelected = selection.size() > 1;
    const bool isModelEmpty = m_model->rowCount(QModelIndex()) == 0;

    switch (operation)
    {
        case Operation::Clear:
            return true;

        case Operation::CloneSelection:
        case Operation::RemoveSelection:
        case Operation::ReplaceSelection:
            return isSelected;

        case Operation::RestoreRemovedItems:
            return !m_model->isTrashBinEmpty();

        case Operation::Undo:
            return m_model->canUndo();

        case Operation::Redo:
            return m_model->canRedo();

        case Operation::Cut:
        case Operation::Copy:
            return isSelected;

        case Operation::Paste:
        {
            const QMimeData* mimeData = QApplication::clipboard()->mimeData();
            return mimeData && (mimeData->hasFormat(PageItemModel::getMimeDataType()) || mimeData->hasImage());
        }

        case Operation::RotateLeft:
        case Operation::RotateRight:
            return isSelected;

        case Operation::ResetRotation:
            return std::any_of(selection.cbegin(), selection.cend(), [this](const QModelIndex& index)
            {
                const PageGroupItem* item = m_model->getItem(index);
                return item && std::any_of(item->groups.cbegin(), item->groups.cend(), [](const PageGroupItem::GroupItem& groupItem)
                {
                    return groupItem.pageAdditionalRotation != pdf::PageRotation::None;
                });
            });

        case Operation::Group:
            return isMultiSelected;
        case Operation::Ungroup:
            return m_model->isGrouped(selection);
        case Operation::RenameGroup:
        case Operation::CropPages:
        case Operation::Properties:
            return isSelected;

        case Operation::SelectNone:
            return isSelected;

        case Operation::SelectAll:
        case Operation::SelectEven:
        case Operation::SelectOdd:
        case Operation::SelectPortrait:
        case Operation::SelectLandscape:
        case Operation::SelectPageRange:
            return !isModelEmpty;

        case Operation::ZoomIn:
            return m_delegate->getPageImageSize() != getMaxPageImageSize();

        case Operation::ZoomOut:
            return m_delegate->getPageImageSize() != getMinPageImageSize();

        case Operation::Unite:
        case Operation::Separate:
        case Operation::SeparateGrouped:
        case Operation::Split:
            return !isModelEmpty;

        case Operation::InsertImage:
        case Operation::InsertEmptyPage:
        case Operation::InsertPDF:
        case Operation::InsertPDFPages:
        case Operation::ConfigurePageGeometry:
        case Operation::GetSource:
        case Operation::BecomeSponsor:
        case Operation::About:
        case Operation::PrepareIconTheme:
        case Operation::ShowDocumentTitle:
        case Operation::ShowDetailsView:
            return true;

        case Operation::OpenWorkspace:
            return true;

        case Operation::SaveWorkspace:
        case Operation::SaveCheckpoint:
            return !isModelEmpty;

        case Operation::LoadCheckpoint:
            return !m_checkpoints.empty();

        case Operation::SortByFileName:
        case Operation::SortBySource:
        case Operation::SortByPageNumber:
        case Operation::SortByType:
        case Operation::ReverseOrder:
            return !isModelEmpty;

        case Operation::SelectVisible:
            return m_filterModel->rowCount(QModelIndex()) > 0;

        case Operation::InvertSelection:
            return !isModelEmpty;

        case Operation::RegroupEvenOdd:
        {
            PageItemModel::SelectionInfo info = m_model->getSelectionInfo(selection);
            return info.isDocumentOnly();
        }

        case Operation::RegroupReversed:
            return !isModelEmpty && !selection.isEmpty();

        case Operation::RegroupPaired:
            return !isModelEmpty && !selection.isEmpty();

        case Operation::RegroupOutline:
        {
            PageItemModel::SelectionInfo info = m_model->getSelectionInfo(selection);
            return info.isSingleDocument();
        }

        case Operation::RegroupAlternatingPages:
        case Operation::RegroupAlternatingPagesReversed:
        {
            PageItemModel::SelectionInfo info = m_model->getSelectionInfo(selection);
            return info.isTwoDocuments();
        }

        default:
            Q_ASSERT(false);
            break;
    }

    return false;
}

void MainWindow::exportAssembledDocuments(std::vector<std::vector<pdf::PDFDocumentManipulator::AssembledPage>> assembledDocuments, const QString& assembleModeText, std::vector<QString> assembledDocumentGroupNames)
{
    if (assembledDocuments.empty())
    {
        QMessageBox::critical(this, tr("Error"), tr("No documents to assemble."));
        return;
    }
    if (assembledDocumentGroupNames.size() < assembledDocuments.size())
    {
        assembledDocumentGroupNames.resize(assembledDocuments.size());
    }

    auto sourceInfo = [this](const pdf::PDFDocumentManipulator::AssembledPage& page)
    {
        QFileInfo info;
        QString name;
        QString extension;
        if (page.documentIndex != -1)
        {
            auto it = m_model->getDocuments().find(page.documentIndex);
            if (it != m_model->getDocuments().cend())
            {
                info = QFileInfo(it->second.fileName);
                name = info.fileName();
                extension = info.suffix();
            }
        }
        else if (page.imageIndex != -1)
        {
            auto it = m_model->getImages().find(page.imageIndex);
            if (it != m_model->getImages().cend())
            {
                const ImageItem& image = it->second;
                info = QFileInfo(!image.fileName.isEmpty() ? image.fileName : image.displayName);
                name = !image.displayName.isEmpty() ? image.displayName : info.fileName();
                extension = !info.suffix().isEmpty() ? info.suffix() : image.format;
            }
        }

        return std::make_tuple(name, info.completeBaseName(), extension);
    };

    AssembleOutputSettingsDialog dialog(m_settings.directory, this);
    dialog.setImageOptimization(m_settings.quality != QualityOriginal, getQualitySettings(m_settings.quality));
    dialog.setOutputPreviewFactory([&]()
    {
        std::vector<AssembleOutputSettingsDialog::OutputPreviewItem> previewItems;
        previewItems.reserve(assembledDocuments.size());
        QSet<QString> generatedNames;
        int outputIndex = 1;
        const int documentCount = int(m_model->getDocuments().size());
        if (!QDir(dialog.getDirectory()).exists())
        {
            previewItems.push_back({ dialog.getDirectory(), QString(), QString(), assembleModeText, tr("Output directory does not exist"), true });
            return previewItems;
        }

        for (const std::vector<pdf::PDFDocumentManipulator::AssembledPage>& assembledPages : assembledDocuments)
        {
            const pdf::PDFDocumentManipulator::AssembledPage samplePage = assembledPages.front();
            const int sourceDocumentIndex = samplePage.documentIndex == -1 ? documentCount + samplePage.imageIndex : samplePage.documentIndex;
            const int sourcePageIndex = qMax(int(samplePage.pageIndex + 1), 1);
            const QString groupName = assembledDocumentGroupNames[outputIndex - 1];
            auto [sourceName, sourceBase, sourceExtension] = sourceInfo(samplePage);
            const QString fileName = createOutputFileName(dialog.getFileName(), dialog.getDirectory(), outputIndex, outputIndex, sourceDocumentIndex, sourcePageIndex, groupName, sourceName, sourceBase, sourceExtension);

            QString status = tr("Ready");
            bool isBlocking = false;
            if (QFile::exists(fileName))
            {
                status = dialog.isOverwriteFiles() ? tr("Will overwrite") : tr("Already exists");
                isBlocking = !dialog.isOverwriteFiles();
            }
            const QString fileNameKey = normalizedOutputPathKey(fileName);
            if (generatedNames.contains(fileNameKey))
            {
                status = tr("Duplicate name");
                isBlocking = true;
            }
            generatedNames.insert(fileNameKey);

            previewItems.push_back({ fileName, QString::number(assembledPages.size()), sourceName, assembleModeText, status, isBlocking });
            ++outputIndex;
        }
        return previewItems;
    });
    // One output document is saved by the standard dialog for saving of a file (it asks,
    // if an existing file is to be replaced). The dialog with the template of the file
    // names is used, when more documents are created.
    const bool isSingleOutput = assembledDocuments.size() == 1;
    QString singleOutputFileName;
    if (isSingleOutput)
    {
        QString proposedFileName;
        const std::vector<AssembleOutputSettingsDialog::OutputPreviewItem> previewItems = dialog.getOutputPreviewItems();
        if (!previewItems.empty() && !previewItems.front().pageCount.isEmpty())
        {
            proposedFileName = previewItems.front().fileName;
        }
        else
        {
            proposedFileName = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath(tr("Document.pdf"));
        }

        singleOutputFileName = QFileDialog::getSaveFileName(this, tr("Save PDF"), proposedFileName, tr("PDF document (*.pdf)"));
        if (singleOutputFileName.isEmpty())
        {
            return;
        }

        if (QFileInfo(singleOutputFileName).suffix().isEmpty())
        {
            singleOutputFileName += ".pdf";
        }

        // The directory and the name are proposed the next time
        const QFileInfo singleOutputFileInfo(singleOutputFileName);
        dialog.setOutput(singleOutputFileInfo.absolutePath(), singleOutputFileInfo.fileName());
        dialog.storeSettings();
    }
    else if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }

    if (m_exportWatcher)
    {
        QMessageBox::warning(this, tr("Export"), tr("Another export is already running."));
        return;
    }

    const int documentCount = int(m_model->getDocuments().size());

    QString directory = dialog.getDirectory();
    if (!directory.isEmpty())
    {
        m_settings.directory = QDir(directory).absolutePath();
        addRecentDirectory(m_settings.directory);
        directory = m_settings.directory;
    }
    QString fileNameTemplate = dialog.getFileName();
    const bool isOverwriteEnabled = isSingleOutput || dialog.isOverwriteFiles();
    pdf::PDFDocumentManipulator::OutlineMode outlineMode = dialog.getOutlineMode();
    const bool isImageOptimizationEnabled = dialog.isImageOptimizationEnabled();
    const pdf::PDFImageOptimizer::Settings imageOptimizationSettings = dialog.getImageOptimizationSettings();

    if (!QDir(directory).exists())
    {
        QMessageBox::critical(this, tr("Error"), tr("Output directory does not exist."));
        return;
    }

    QSet<QString> generatedFileNames;
    std::vector<QString> outputFileNames;
    outputFileNames.reserve(assembledDocuments.size());
    int validationOutputIndex = 1;
    for (const std::vector<pdf::PDFDocumentManipulator::AssembledPage>& assembledPages : assembledDocuments)
    {
        const pdf::PDFDocumentManipulator::AssembledPage samplePage = assembledPages.front();
        const int validationSourceDocumentIndex = samplePage.documentIndex == -1 ? documentCount + samplePage.imageIndex : samplePage.documentIndex;
        const int validationSourcePageIndex = qMax(int(samplePage.pageIndex + 1), 1);
        const QString validationGroupName = assembledDocumentGroupNames[validationOutputIndex - 1];
        auto [validationSourceName, validationSourceBase, validationSourceExtension] = sourceInfo(samplePage);
        // The name selected in the dialog for saving of a file is used as it is (no placeholders)
        const QString validationFileName = isSingleOutput ? singleOutputFileName : createOutputFileName(fileNameTemplate, directory, validationOutputIndex, validationOutputIndex, validationSourceDocumentIndex, validationSourcePageIndex, validationGroupName, validationSourceName, validationSourceBase, validationSourceExtension);

        const QString validationFileNameKey = normalizedOutputPathKey(validationFileName);
        if (generatedFileNames.contains(validationFileNameKey))
        {
            QMessageBox::critical(this, tr("Error"), tr("Output file name '%1' is generated more than once. Please change the file template.").arg(validationFileName));
            return;
        }
        generatedFileNames.insert(validationFileNameKey);

        if (!isOverwriteEnabled && QFile::exists(validationFileName))
        {
            QMessageBox::critical(this, tr("Error"), tr("Document with filename '%1' already exists.").arg(validationFileName));
            return;
        }

        outputFileNames.push_back(validationFileName);
        ++validationOutputIndex;
    }

    ExportJob job;
    job.documents = m_model->getDocuments();
    job.images = m_model->getImages();
    job.assembledDocuments = std::move(assembledDocuments);
    job.outputFileNames = std::move(outputFileNames);
    job.overwriteFiles = isOverwriteEnabled;
    job.outlineMode = outlineMode;
    job.optimizeImages = isImageOptimizationEnabled;
    job.imageOptimizationSettings = imageOptimizationSettings;
    job.hasPageGeometrySettings = m_hasPageGeometrySettings;
    job.pageGeometrySettings = m_pageGeometrySettings;
    job.progress = m_exportProgress;

    setExportInProgress(true);
    m_exportProgressLabel->setText(tr("Preparing export..."));
    m_exportProgressLabel->show();
    m_exportProgressBar->setValue(0);
    m_exportProgressBar->show();

    m_exportWatcher = new QFutureWatcher<ExportResult>(this);
    connect(m_exportWatcher, &QFutureWatcher<ExportResult>::finished, this, &MainWindow::onExportFinished);
    m_exportWatcher->setFuture(QtConcurrent::run([job = std::move(job)]() mutable
    {
        return runExportJob(std::move(job));
    }));
}

void MainWindow::splitDocuments()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Split PDF"));

    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    QLabel* scopeLabel = new QLabel(getSelectedRows().isEmpty() ? tr("Split the whole workspace.") : tr("Split the selected workspace items."), &dialog);
    layout->addWidget(scopeLabel);

    QFormLayout* formLayout = new QFormLayout();
    QComboBox* modeComboBox = new QComboBox(&dialog);
    modeComboBox->addItem(tr("Every page"), static_cast<int>(SplitMode::EveryPage));
    modeComboBox->addItem(tr("Every N pages"), static_cast<int>(SplitMode::EveryNPages));
    modeComboBox->addItem(tr("At selected page numbers"), static_cast<int>(SplitMode::PageNumbers));
    modeComboBox->addItem(tr("At top-level bookmarks"), static_cast<int>(SplitMode::TopLevelBookmarks));
    modeComboBox->addItem(tr("By approximate output file size"), static_cast<int>(SplitMode::ApproximateSize));
    formLayout->addRow(tr("Split"), modeComboBox);

    QLabel* pagesPerDocumentLabel = new QLabel(tr("Pages per document"), &dialog);
    QSpinBox* pagesPerDocumentSpinBox = new QSpinBox(&dialog);
    pagesPerDocumentSpinBox->setRange(1, 1000000);
    pagesPerDocumentSpinBox->setValue(10);
    formLayout->addRow(pagesPerDocumentLabel, pagesPerDocumentSpinBox);

    QLabel* pageNumbersLabel = new QLabel(tr("Start new document at pages"), &dialog);
    QLineEdit* pageNumbersLineEdit = new QLineEdit(&dialog);
    pageNumbersLineEdit->setPlaceholderText(tr("10, 20, 35"));
    formLayout->addRow(pageNumbersLabel, pageNumbersLineEdit);

    QLabel* approximateSizeLabel = new QLabel(tr("Approximate size"), &dialog);
    QDoubleSpinBox* approximateSizeSpinBox = new QDoubleSpinBox(&dialog);
    approximateSizeSpinBox->setRange(0.1, 102400.0);
    approximateSizeSpinBox->setDecimals(1);
    approximateSizeSpinBox->setValue(10.0);
    approximateSizeSpinBox->setSuffix(tr(" MB"));
    formLayout->addRow(approximateSizeLabel, approximateSizeSpinBox);
    layout->addLayout(formLayout);

    QLabel* approximationNoteLabel = new QLabel(tr("Approximate size split is estimated from source file sizes; actual PDF output size can vary."), &dialog);
    approximationNoteLabel->setWordWrap(true);
    layout->addWidget(approximationNoteLabel);

    QLabel* resultLabel = new QLabel(&dialog);
    resultLabel->setWordWrap(true);
    layout->addWidget(resultLabel);

    QDialogButtonBox* buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttonBox);

    auto createSplitDocuments = [&]() -> std::vector<std::vector<pdf::PDFDocumentManipulator::AssembledPage>>
    {
        const QModelIndexList indexes = getSelectedRowsOrAll();
        const SplitMode mode = SplitMode(modeComboBox->currentData().toInt());

        switch (mode)
        {
            case SplitMode::EveryPage:
                return m_model->getSplitAssembledPagesEveryN(indexes, 1);

            case SplitMode::EveryNPages:
                return m_model->getSplitAssembledPagesEveryN(indexes, pagesPerDocumentSpinBox->value());

            case SplitMode::PageNumbers:
            {
                bool ok = false;
                const std::vector<int> pagePositions = parseSplitPagePositions(pageNumbersLineEdit->text(), &ok);
                if (!ok)
                {
                    return {};
                }
                return m_model->getSplitAssembledPagesAtPagePositions(indexes, pagePositions);
            }

            case SplitMode::TopLevelBookmarks:
            {
                const PageItemModel::SelectionInfo info = m_model->getSelectionInfo(indexes);
                if (!info.isSingleDocument())
                {
                    return {};
                }

                const std::map<int, DocumentItem>& documents = m_model->getDocuments();
                auto it = documents.find(info.firstDocumentIndex);
                if (it == documents.cend())
                {
                    return {};
                }

                const std::vector<pdf::PDFInteger> pageIndices = getTopLevelBookmarkPageIndices(&it->second.document);
                if (pageIndices.empty())
                {
                    return {};
                }

                return m_model->getSplitAssembledPagesAtDocumentPages(indexes, pageIndices);
            }

            case SplitMode::ApproximateSize:
            {
                const qint64 maximumSizeBytes = qint64(approximateSizeSpinBox->value() * 1024.0 * 1024.0);
                return m_model->getSplitAssembledPagesByApproximateSize(indexes, maximumSizeBytes);
            }

            default:
                Q_ASSERT(false);
                break;
        }

        return {};
    };

    auto updateDialog = [&]()
    {
        const SplitMode mode = SplitMode(modeComboBox->currentData().toInt());
        const bool isEveryNPages = mode == SplitMode::EveryNPages;
        const bool isPageNumbers = mode == SplitMode::PageNumbers;
        const bool isApproximateSize = mode == SplitMode::ApproximateSize;

        pagesPerDocumentLabel->setVisible(isEveryNPages);
        pagesPerDocumentSpinBox->setVisible(isEveryNPages);
        pageNumbersLabel->setVisible(isPageNumbers);
        pageNumbersLineEdit->setVisible(isPageNumbers);
        approximateSizeLabel->setVisible(isApproximateSize);
        approximateSizeSpinBox->setVisible(isApproximateSize);
        approximationNoteLabel->setVisible(isApproximateSize);

        QString message;
        bool isValid = true;
        if (mode == SplitMode::PageNumbers)
        {
            bool ok = false;
            parseSplitPagePositions(pageNumbersLineEdit->text(), &ok);
            if (!ok)
            {
                isValid = false;
                message = tr("Enter one or more page numbers, for example 10, 20, 35.");
            }
        }
        else if (mode == SplitMode::TopLevelBookmarks)
        {
            const PageItemModel::SelectionInfo info = m_model->getSelectionInfo(getSelectedRowsOrAll());
            if (!info.isSingleDocument())
            {
                isValid = false;
                message = tr("Top-level bookmark split requires exactly one source PDF.");
            }
        }

        const std::vector<std::vector<pdf::PDFDocumentManipulator::AssembledPage>> documents = isValid ? createSplitDocuments() : std::vector<std::vector<pdf::PDFDocumentManipulator::AssembledPage>>();
        if (isValid && documents.empty())
        {
            isValid = false;
            message = mode == SplitMode::TopLevelBookmarks ? tr("No top-level bookmarks with page destinations were found.") : tr("No output documents would be created.");
        }
        else if (isValid)
        {
            message = tr("%1 output document(s) will be created before writing files.").arg(documents.size());
        }

        resultLabel->setText(message);
        buttonBox->button(QDialogButtonBox::Ok)->setEnabled(isValid);
    };

    connect(modeComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), &dialog, updateDialog);
    connect(pagesPerDocumentSpinBox, QOverload<int>::of(&QSpinBox::valueChanged), &dialog, updateDialog);
    connect(pageNumbersLineEdit, &QLineEdit::textChanged, &dialog, updateDialog);
    connect(approximateSizeSpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged), &dialog, updateDialog);
    connect(buttonBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttonBox->button(QDialogButtonBox::Ok), &QPushButton::clicked, &dialog, [&]()
    {
        std::vector<std::vector<pdf::PDFDocumentManipulator::AssembledPage>> assembledDocuments = createSplitDocuments();
        if (assembledDocuments.empty())
        {
            QMessageBox::warning(&dialog, tr("Split PDF"), tr("No output documents would be created."));
            return;
        }

        dialog.accept();
        const SplitMode mode = SplitMode(modeComboBox->currentData().toInt());
        exportAssembledDocuments(qMove(assembledDocuments), mode == SplitMode::ApproximateSize ? tr("Split documents (approximate size)") : tr("Split documents"));
    });

    updateDialog();
    dialog.exec();
}

void MainWindow::selectPageRange()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Select Page Range"));

    QVBoxLayout* layout = new QVBoxLayout(&dialog);

    QLabel* descriptionLabel = new QLabel(tr("Use workspace order for visible items, or original PDF page numbers for the current source document."), &dialog);
    descriptionLabel->setWordWrap(true);
    layout->addWidget(descriptionLabel);

    QFormLayout* formLayout = new QFormLayout();
    QLineEdit* rangeEdit = new QLineEdit(&dialog);
    rangeEdit->setPlaceholderText(tr("1-3, 8, 10-12"));
    formLayout->addRow(tr("Range"), rangeEdit);

    QComboBox* scopeComboBox = new QComboBox(&dialog);
    scopeComboBox->addItem(tr("Select in whole workspace (visible order)"), 0);
    scopeComboBox->addItem(tr("Select within current source document (original page numbers)"), 1);
    formLayout->addRow(tr("Scope"), scopeComboBox);

    QComboBox* selectionModeComboBox = new QComboBox(&dialog);
    selectionModeComboBox->addItem(tr("Replace current selection"), 0);
    selectionModeComboBox->addItem(tr("Add to current selection"), 1);
    formLayout->addRow(tr("Selection"), selectionModeComboBox);
    layout->addLayout(formLayout);

    QLabel* resultLabel = new QLabel(&dialog);
    resultLabel->setWordWrap(true);
    layout->addWidget(resultLabel);

    QDialogButtonBox* buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttonBox);

    auto getCurrentSourceDocumentIndex = [&]() -> int
    {
        QModelIndexList selection = getSelectedRows();
        if (selection.isEmpty())
        {
            const QModelIndex currentProxyIndex = ui->documentItemsView->currentIndex();
            const QModelIndex currentSourceIndex = m_filterModel->mapToSource(currentProxyIndex);
            if (currentSourceIndex.isValid())
            {
                selection << m_model->index(currentSourceIndex.row(), 0, QModelIndex());
            }
        }

        for (const QModelIndex& index : selection)
        {
            const PageGroupItem* item = m_model->getItem(index);
            if (!item)
            {
                continue;
            }

            for (const PageGroupItem::GroupItem& groupItem : item->groups)
            {
                if (groupItem.pageType == PT_DocumentPage && groupItem.documentIndex != -1)
                {
                    return groupItem.documentIndex;
                }
            }
        }

        return -1;
    };

    auto createSelection = [&](QString* errorMessage) -> QItemSelection
    {
        QItemSelection selection;
        const bool useCurrentSource = scopeComboBox->currentData().toInt() == 1;
        if (rangeEdit->text().trimmed().isEmpty())
        {
            if (errorMessage)
            {
                *errorMessage = tr("Enter a page range, for example 1-3, 8, 10-12.");
            }
            return selection;
        }

        if (useCurrentSource)
        {
            const int documentIndex = getCurrentSourceDocumentIndex();
            auto documentIt = m_model->getDocuments().find(documentIndex);
            if (documentIt == m_model->getDocuments().cend())
            {
                if (errorMessage)
                {
                    *errorMessage = tr("Select a workspace item from a PDF source first.");
                }
                return selection;
            }

            QString parseError;
            const std::vector<pdf::PDFInteger> pages = PDFPageImportDialog::parsePageRangeText(rangeEdit->text(), documentIt->second.document.getCatalog()->getPageCount(), &parseError);
            if (!parseError.isEmpty())
            {
                if (errorMessage)
                {
                    *errorMessage = parseError;
                }
                return selection;
            }

            QSet<pdf::PDFInteger> pageSet;
            for (pdf::PDFInteger page : pages)
            {
                pageSet.insert(page);
            }

            for (const QModelIndex& rowIndex : getVisibleRows())
            {
                const PageGroupItem* item = m_model->getItem(rowIndex);
                if (!item)
                {
                    continue;
                }

                const bool matches = std::any_of(item->groups.cbegin(), item->groups.cend(), [&](const PageGroupItem::GroupItem& groupItem)
                {
                    return groupItem.pageType == PT_DocumentPage && groupItem.documentIndex == documentIndex && pageSet.contains(groupItem.pageIndex);
                });

                if (matches)
                {
                    selection.select(rowIndex, rowIndex);
                }
            }
        }
        else
        {
            const int visibleRowCount = m_filterModel->rowCount(QModelIndex());
            QString parseError;
            const std::vector<pdf::PDFInteger> positions = PDFPageImportDialog::parsePageRangeText(rangeEdit->text(), visibleRowCount, &parseError);
            if (!parseError.isEmpty())
            {
                if (errorMessage)
                {
                    *errorMessage = parseError;
                }
                return selection;
            }

            for (pdf::PDFInteger position : positions)
            {
                const QModelIndex proxyIndex = m_filterModel->index(int(position - 1), 0, QModelIndex());
                const QModelIndex sourceIndex = m_filterModel->mapToSource(proxyIndex);
                if (sourceIndex.isValid())
                {
                    selection.select(m_model->index(sourceIndex.row(), 0, QModelIndex()), m_model->index(sourceIndex.row(), 0, QModelIndex()));
                }
            }
        }

        if (selection.isEmpty() && errorMessage)
        {
            *errorMessage = tr("No visible workspace items match this page range.");
        }

        return selection;
    };

    auto updateDialog = [&]()
    {
        QString errorMessage;
        const QItemSelection selection = createSelection(&errorMessage);
        const bool isValid = !selection.isEmpty();
        resultLabel->setText(isValid ? tr("%1 visible workspace item(s) will be selected.").arg(selection.indexes().size()) : errorMessage);
        buttonBox->button(QDialogButtonBox::Ok)->setEnabled(isValid);
    };

    connect(rangeEdit, &QLineEdit::textChanged, &dialog, updateDialog);
    connect(scopeComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), &dialog, updateDialog);
    connect(selectionModeComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), &dialog, updateDialog);
    connect(buttonBox, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttonBox->button(QDialogButtonBox::Ok), &QPushButton::clicked, &dialog, [&]()
    {
        QString errorMessage;
        const QItemSelection selection = createSelection(&errorMessage);
        if (selection.isEmpty())
        {
            QMessageBox::warning(&dialog, tr("Select Page Range"), errorMessage);
            return;
        }

        const bool addToExisting = selectionModeComboBox->currentData().toInt() == 1;
        selectSourceSelection(selection, addToExisting);
        dialog.accept();
    });

    updateDialog();
    dialog.exec();
}

QJsonObject MainWindow::createWorkspaceStateJson() const
{
    QJsonObject state;
    QJsonArray imageDisplayNames;
    for (const auto& imageItem : m_model->getImages())
    {
        QJsonObject imageObject;
        imageObject["id"] = imageItem.first;
        imageObject["displayName"] = imageItem.second.displayName;
        imageDisplayNames.append(imageObject);
    }
    state["imageDisplayNames"] = imageDisplayNames;

    QJsonArray itemsArray;
    for (const PageGroupItem& item : m_model->getPageGroupItems())
    {
        QJsonObject itemObject;
        itemObject["customName"] = item.customName;

        QJsonArray groupsArray;
        for (const PageGroupItem::GroupItem& groupItem : item.groups)
        {
            QJsonObject groupObject;
            groupObject["type"] = int(groupItem.pageType);
            groupObject["documentIndex"] = groupItem.documentIndex;
            groupObject["imageIndex"] = int(groupItem.imageIndex);
            groupObject["pageIndex"] = qint64(groupItem.pageIndex);
            groupObject["sizeMM"] = sizeToJson(groupItem.rotatedPageDimensionsMM);
            groupObject["cropMarginsMM"] = marginsToJson(groupItem.cropMarginsMM);
            groupObject["rotation"] = pageRotationToInt(groupItem.pageAdditionalRotation);
            groupsArray.append(groupObject);
        }
        itemObject["groups"] = groupsArray;
        itemsArray.append(itemObject);
    }
    state["items"] = itemsArray;
    return state;
}

bool MainWindow::restoreWorkspaceStateFromJson(const QJsonObject& state, QString* errorMessage)
{
    const std::map<int, DocumentItem>& documents = m_model->getDocuments();
    std::map<int, ImageItem> images = m_model->getImages();

    const QJsonArray imageDisplayNames = state["imageDisplayNames"].toArray();
    for (const QJsonValue& value : imageDisplayNames)
    {
        const QJsonObject object = value.toObject();
        const int id = object["id"].toInt(-1);
        auto it = images.find(id);
        if (it != images.end())
        {
            it->second.displayName = object["displayName"].toString(it->second.displayName);
        }
    }

    std::vector<PageGroupItem> pageGroupItems;
    const QJsonArray itemsArray = state["items"].toArray();
    pageGroupItems.reserve(itemsArray.size());
    for (const QJsonValue& itemValue : itemsArray)
    {
        const QJsonObject itemObject = itemValue.toObject();
        PageGroupItem item;
        item.customName = itemObject["customName"].toString();

        const QJsonArray groupsArray = itemObject["groups"].toArray();
        for (const QJsonValue& groupValue : groupsArray)
        {
            const QJsonObject groupObject = groupValue.toObject();
            PageGroupItem::GroupItem groupItem;
            groupItem.pageType = PageType(groupObject["type"].toInt(int(PT_DocumentPage)));
            groupItem.documentIndex = groupObject["documentIndex"].toInt(-1);
            groupItem.imageIndex = groupObject["imageIndex"].toInt(-1);
            groupItem.pageIndex = groupObject["pageIndex"].toInteger(-1);
            groupItem.rotatedPageDimensionsMM = sizeFromJson(groupObject["sizeMM"].toObject(), QSizeF(210.0, 297.0));
            groupItem.cropMarginsMM = marginsFromJson(groupObject["cropMarginsMM"].toObject(), QMarginsF());
            groupItem.pageAdditionalRotation = pageRotationFromInt(groupObject["rotation"].toInt());

            if (groupItem.pageType == PT_DocumentPage)
            {
                auto documentIt = documents.find(groupItem.documentIndex);
                if (documentIt == documents.end())
                {
                    if (errorMessage)
                    {
                        *errorMessage = tr("Workspace references a PDF source that is not loaded.");
                    }
                    return false;
                }

                const pdf::PDFInteger pageCount = documentIt->second.document.getCatalog()->getPageCount();
                if (groupItem.pageIndex < 1 || groupItem.pageIndex > pageCount)
                {
                    if (errorMessage)
                    {
                        *errorMessage = tr("Workspace references page %1 outside the loaded PDF source '%2'.")
                                .arg(groupItem.pageIndex)
                                .arg(QFileInfo(documentIt->second.fileName).fileName());
                    }
                    return false;
                }
            }
            if (groupItem.pageType == PT_Image && images.find(groupItem.imageIndex) == images.end())
            {
                if (errorMessage)
                {
                    *errorMessage = tr("Workspace references an image source that is not loaded.");
                }
                return false;
            }

            item.groups.push_back(groupItem);
        }

        if (!item.groups.empty())
        {
            pageGroupItems.push_back(std::move(item));
        }
    }

    m_model->setWorkspaceState(std::move(images), std::move(pageGroupItems));
    QPixmapCache::clear();
    updateActions();
    return true;
}

QJsonObject MainWindow::createProjectJson() const
{
    QJsonObject project;
    project["format"] = QStringLiteral("Pdf4QtPageMasterWorkspace");
    project["version"] = 1;

    QJsonArray documentsArray;
    for (const auto& documentItem : m_model->getDocuments())
    {
        QJsonObject object;
        object["id"] = documentItem.first;
        object["path"] = documentItem.second.fileName;
        documentsArray.append(object);
    }
    project["documents"] = documentsArray;

    QJsonArray imagesArray;
    for (const auto& imageItem : m_model->getImages())
    {
        const ImageItem& image = imageItem.second;
        QJsonObject object;
        object["id"] = imageItem.first;
        object["fileName"] = image.fileName;
        object["displayName"] = image.displayName;
        object["sourcePath"] = image.sourcePath;
        object["format"] = image.format;

        QByteArray embeddedData = image.imageData;
        QString embeddedFormat = image.format;
        if (embeddedData.isEmpty() && !image.image.isNull())
        {
            QBuffer buffer(&embeddedData);
            buffer.open(QIODevice::WriteOnly);
            image.image.save(&buffer, "PNG");
            embeddedFormat = QStringLiteral("png");
        }
        object["embeddedFormat"] = embeddedFormat;
        object["embeddedData"] = QString::fromLatin1(embeddedData.toBase64());
        imagesArray.append(object);
    }
    project["images"] = imagesArray;

    project["workspace"] = createWorkspaceStateJson();

    QJsonArray checkpointsArray;
    for (const WorkspaceCheckpoint& checkpoint : m_checkpoints)
    {
        QJsonObject checkpointObject;
        checkpointObject["name"] = checkpoint.name;
        checkpointObject["state"] = checkpoint.state;
        checkpointsArray.append(checkpointObject);
    }
    project["checkpoints"] = checkpointsArray;

    QJsonObject settingsObject;
    settingsObject["directory"] = m_settings.directory;
    QJsonObject pageGeometryObject;
    pageGeometryObject["enabled"] = m_hasPageGeometrySettings;
    pageGeometryObject["settings"] = pageGeometrySettingsToJson(m_pageGeometrySettings);
    settingsObject["pageGeometry"] = pageGeometryObject;
    project["settings"] = settingsObject;

    return project;
}

bool MainWindow::loadProjectJson(const QJsonObject& project, QString* errorMessage)
{
    if (project["format"].toString() != QStringLiteral("Pdf4QtPageMasterWorkspace"))
    {
        if (errorMessage)
        {
            *errorMessage = tr("The selected file is not a PageMaster workspace project.");
        }
        return false;
    }

    std::map<int, DocumentItem> documents;
    QStringList missingSources;
    const QJsonArray documentsArray = project["documents"].toArray();
    for (const QJsonValue& value : documentsArray)
    {
        const QJsonObject object = value.toObject();
        const int id = object["id"].toInt(-1);
        const QString path = object["path"].toString();
        if (id < 0 || path.isEmpty())
        {
            continue;
        }
        if (!QFileInfo::exists(path))
        {
            missingSources << path;
            continue;
        }

        QFileInfo fileInfo(path);
        auto queryPassword = [this, &fileInfo](bool* ok)
        {
            *ok = false;
            return QInputDialog::getText(this, tr("Encrypted document"), tr("Enter password to access document '%1'").arg(fileInfo.fileName()), QLineEdit::Password, QString(), ok);
        };

        pdf::PDFDocumentReader reader(nullptr, qMove(queryPassword), true, false);
        pdf::PDFDocument document = reader.readFromFile(path);
        if (reader.getReadingResult() != pdf::PDFDocumentReader::Result::OK)
        {
            if (errorMessage)
            {
                *errorMessage = reader.getErrorMessage();
            }
            return false;
        }
        documents[id] = { path, qMove(document) };
    }

    std::map<int, ImageItem> images;
    const QJsonArray imagesArray = project["images"].toArray();
    for (const QJsonValue& value : imagesArray)
    {
        const QJsonObject object = value.toObject();
        const int id = object["id"].toInt(-1);
        if (id < 0)
        {
            continue;
        }

        ImageItem imageItem;
        imageItem.fileName = object["fileName"].toString();
        imageItem.displayName = object["displayName"].toString();
        imageItem.sourcePath = object["sourcePath"].toString();
        imageItem.format = object["format"].toString();

        const QString imagePath = !imageItem.sourcePath.isEmpty() ? imageItem.sourcePath : imageItem.fileName;
        if (!imagePath.isEmpty() && QFileInfo::exists(imagePath))
        {
            QFile file(imagePath);
            if (file.open(QFile::ReadOnly))
            {
                imageItem.imageData = file.readAll();
            }
            QImageReader reader(imagePath);
            imageItem.image = reader.read();
            if (imageItem.format.isEmpty())
            {
                imageItem.format = QString::fromLatin1(reader.format()).toLower();
            }
        }

        if (imageItem.image.isNull())
        {
            imageItem.imageData = QByteArray::fromBase64(object["embeddedData"].toString().toLatin1());
            imageItem.image.loadFromData(imageItem.imageData);
            if (imageItem.format.isEmpty())
            {
                imageItem.format = object["embeddedFormat"].toString();
            }
        }

        if (imageItem.image.isNull())
        {
            missingSources << imagePath;
            continue;
        }

        images[id] = std::move(imageItem);
    }

    if (!missingSources.isEmpty())
    {
        if (errorMessage)
        {
            *errorMessage = tr("The following workspace sources are missing:\n%1").arg(missingSources.join(QLatin1Char('\n')));
        }
        return false;
    }

    m_model->setWorkspaceData(std::move(documents), std::move(images), {});
    if (!restoreWorkspaceStateFromJson(project["workspace"].toObject(), errorMessage))
    {
        return false;
    }

    m_checkpoints.clear();
    const QJsonArray checkpointsArray = project["checkpoints"].toArray();
    for (const QJsonValue& value : checkpointsArray)
    {
        const QJsonObject checkpointObject = value.toObject();
        WorkspaceCheckpoint checkpoint;
        checkpoint.name = checkpointObject["name"].toString();
        checkpoint.state = checkpointObject["state"].toObject();
        if (!checkpoint.name.isEmpty() && !checkpoint.state.isEmpty())
        {
            m_checkpoints.push_back(std::move(checkpoint));
        }
    }

    const QJsonObject settingsObject = project["settings"].toObject();
    m_settings.directory = settingsObject["directory"].toString(m_settings.directory);
    const QJsonObject pageGeometryObject = settingsObject["pageGeometry"].toObject();
    m_hasPageGeometrySettings = pageGeometryObject["enabled"].toBool(false);
    if (pageGeometryObject.contains("settings"))
    {
        m_pageGeometrySettings = pageGeometrySettingsFromJson(pageGeometryObject["settings"].toObject());
    }

    updateActions();
    return true;
}

void MainWindow::saveWorkspace()
{
    QString fileName = QFileDialog::getSaveFileName(this, tr("Save Workspace"), m_settings.directory, tr("PageMaster Workspace (*.pagemaster)"));
    if (fileName.isEmpty())
    {
        return;
    }
    if (!fileName.endsWith(QStringLiteral(".pagemaster"), Qt::CaseInsensitive))
    {
        fileName += QStringLiteral(".pagemaster");
    }

    QSaveFile file(fileName);
    if (!file.open(QIODevice::WriteOnly))
    {
        QMessageBox::critical(this, tr("Error"), tr("Cannot write workspace file '%1'.").arg(fileName));
        return;
    }

    const QJsonDocument document(createProjectJson());
    file.write(document.toJson(QJsonDocument::Indented));
    if (!file.commit())
    {
        QMessageBox::critical(this, tr("Error"), tr("Cannot write workspace file '%1'.").arg(fileName));
        return;
    }

    m_settings.directory = QFileInfo(fileName).absolutePath();
    addRecentWorkspaceFile(fileName);
}

void MainWindow::openWorkspace()
{
    const QString fileName = QFileDialog::getOpenFileName(this, tr("Open Workspace"), m_settings.directory, tr("PageMaster Workspace (*.pagemaster)"));
    if (fileName.isEmpty())
    {
        return;
    }
    openWorkspaceFile(fileName);
}

void MainWindow::saveCheckpoint()
{
    const QString defaultName = tr("Checkpoint #%1").arg(m_checkpoints.size() + 1);
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Save Checkpoint"), tr("Checkpoint name"), QLineEdit::Normal, defaultName, &ok).trimmed();
    if (!ok || name.isEmpty())
    {
        return;
    }

    WorkspaceCheckpoint checkpoint;
    checkpoint.name = name;
    checkpoint.state = createWorkspaceStateJson();
    m_checkpoints.push_back(std::move(checkpoint));
    updateActions();
}

void MainWindow::loadCheckpoint()
{
    QStringList checkpointNames;
    for (const WorkspaceCheckpoint& checkpoint : m_checkpoints)
    {
        checkpointNames << checkpoint.name;
    }

    bool ok = false;
    const QString name = QInputDialog::getItem(this, tr("Load Checkpoint"), tr("Checkpoint"), checkpointNames, qMax(0, checkpointNames.size() - 1), false, &ok);
    if (!ok || name.isEmpty())
    {
        return;
    }

    auto it = std::find_if(m_checkpoints.cbegin(), m_checkpoints.cend(), [&name](const WorkspaceCheckpoint& checkpoint) { return checkpoint.name == name; });
    if (it == m_checkpoints.cend())
    {
        return;
    }

    QString errorMessage;
    if (!restoreWorkspaceStateFromJson(it->state, &errorMessage))
    {
        QMessageBox::critical(this, tr("Error"), errorMessage);
    }
}

void MainWindow::performOperation(Operation operation)
{
    if (!isEnabled() || m_isExporting)
    {
        return;
    }

    switch (operation)
    {
        case Operation::Clear:
        {
            m_model->clear();
            m_checkpoints.clear();
            QPixmapCache::clear();
            updateActions();
            break;
        }
        case Operation::CloneSelection:
        {
            m_model->cloneSelection(getSelectedRows());
            break;
        }

        case Operation::RemoveSelection:
        {
            m_model->removeSelection(getSelectedRows());
            break;
        }

        case Operation::RestoreRemovedItems:
        {
            QModelIndexList restoredItemIndices = m_model->restoreRemovedItems();
            QItemSelection itemSelection;
            for (const QModelIndex& index : restoredItemIndices)
            {
                itemSelection.select(index, index);
            }
            selectSourceSelection(itemSelection);
            break;
        }

        case Operation::Undo:
        {
            m_model->undo();
            break;
        }

        case Operation::Redo:
        {
            m_model->redo();
            break;
        }

        case Operation::Cut:
        case Operation::Copy:
        {
            QModelIndexList indices = getSelectedRows();

            if (indices.isEmpty())
            {
                return;
            }

            if (QMimeData* mimeData = m_model->mimeData(indices))
            {
                QApplication::clipboard()->setMimeData(mimeData);
            }

            ui->documentItemsView->clearSelection();
            m_dropAction = (operation == Operation::Cut) ? Qt::MoveAction : Qt::CopyAction;
            break;
        }

        case Operation::Paste:
        {
            QModelIndexList indices = getSelectedRows();

            int insertRow = m_model->rowCount(QModelIndex()) - 1;
            if (!indices.isEmpty())
            {
                insertRow = indices.back().row();
            }

            QModelIndex insertIndex = m_model->index(insertRow, 0, QModelIndex());
            const QMimeData* mimeData = QApplication::clipboard()->mimeData();
            if (m_model->canDropMimeData(mimeData, m_dropAction, -1, -1, insertIndex))
            {
                m_model->dropMimeData(mimeData, m_dropAction, -1, -1, insertIndex);
            }
            else if (mimeData && mimeData->hasImage())
            {
                QImage image = mimeData->imageData().value<QImage>();
                if (!image.isNull())
                {
                    m_model->insertImage(qMove(image), insertIndex);
                }
            }
            break;
        }

        case Operation::Group:
            m_model->group(getSelectedRows());
            break;

        case Operation::Ungroup:
            m_model->ungroup(getSelectedRows());
            break;

        case Operation::SelectNone:
            ui->documentItemsView->clearSelection();
            break;

        case Operation::SelectAll:
            ui->documentItemsView->selectAll();
            break;

        case Operation::SelectEven:
            selectSourceSelection(m_model->getSelectionEven());
            break;

        case Operation::SelectOdd:
            selectSourceSelection(m_model->getSelectionOdd());
            break;

        case Operation::SelectPortrait:
            selectSourceSelection(m_model->getSelectionPortrait());
            break;

        case Operation::SelectLandscape:
            selectSourceSelection(m_model->getSelectionLandscape());
            break;

        case Operation::SelectVisible:
        {
            QItemSelection itemSelection;
            for (const QModelIndex& index : getVisibleRows())
            {
                itemSelection.select(index, index);
            }
            selectSourceSelection(itemSelection);
            break;
        }

        case Operation::SelectPageRange:
            selectPageRange();
            break;

        case Operation::ZoomIn:
        {
            QSize pageImageSize = m_delegate->getPageImageSize();
            pageImageSize *= 1.2;
            pageImageSize = pageImageSize.boundedTo(getMaxPageImageSize());

            if (pageImageSize != m_delegate->getPageImageSize())
            {
                m_delegate->setPageImageSize(pageImageSize);
            }
            break;
        }

        case Operation::ZoomOut:
        {
            QSize pageImageSize = m_delegate->getPageImageSize();
            pageImageSize /= 1.2;
            pageImageSize = pageImageSize.expandedTo(getMinPageImageSize());

            if (pageImageSize != m_delegate->getPageImageSize())
            {
                m_delegate->setPageImageSize(pageImageSize);
            }
            break;
        }

        case Operation::RotateLeft:
            m_model->rotateLeft(getSelectedRows());
            break;

        case Operation::RotateRight:
            m_model->rotateRight(getSelectedRows());
            break;

        case Operation::ResetRotation:
            m_model->resetRotation(getSelectedRows());
            break;

        case Operation::GetSource:
            QDesktopServices::openUrl(QUrl("https://github.com/JakubMelka/PDF4QT"));
            break;

        case Operation::BecomeSponsor:
            QDesktopServices::openUrl(QUrl("https://github.com/sponsors/JakubMelka"));
            break;

        case Operation::InsertEmptyPage:
            m_model->insertEmptyPage(getSelectedRows());
            break;

        case Operation::ConfigurePageGeometry:
        {
            pdf::PDFPageGeometryDialog dialog(this);

            std::vector<std::vector<pdf::PDFDocumentManipulator::AssembledPage>> assembledPages = m_model->getAssembledPages(PageItemModel::AssembleMode::Unite);
            const pdf::PDFInteger pageCount = assembledPages.empty() ? 0 : pdf::PDFInteger(assembledPages.front().size());
            dialog.setPageCount(pageCount);

            if (m_hasPageGeometrySettings)
            {
                dialog.setSettings(m_pageGeometrySettings);
            }

            if (dialog.exec() == QDialog::Accepted)
            {
                m_pageGeometrySettings = dialog.getSettings();
                m_hasPageGeometrySettings = true;
            }
            break;
        }

        case Operation::About:
        {
            PDFAboutDialog aboutDialog(this);
            aboutDialog.exec();
            break;
        }

        case Operation::PrepareIconTheme:
            m_iconTheme.prepareTheme();
            break;

        case Operation::ShowDocumentTitle:
            m_model->setShowTitleInDescription(ui->actionShow_Document_Title_in_Items->isChecked());
            break;

        case Operation::ShowDetailsView:
            setDetailsViewVisible(ui->actionShowDetailsView->isChecked());
            break;

        case Operation::SortByFileName:
            m_model->sortItems(getSelectedRowsForOrdering(), PageItemModel::SortMode::FileName, Qt::AscendingOrder);
            break;

        case Operation::SortBySource:
            m_model->sortItems(getSelectedRowsForOrdering(), PageItemModel::SortMode::Source, Qt::AscendingOrder);
            break;

        case Operation::SortByPageNumber:
            m_model->sortItems(getSelectedRowsForOrdering(), PageItemModel::SortMode::PageNumber, Qt::AscendingOrder);
            break;

        case Operation::SortByType:
            m_model->sortItems(getSelectedRowsForOrdering(), PageItemModel::SortMode::Type, Qt::AscendingOrder);
            break;

        case Operation::ReverseOrder:
            m_model->reverseItems(getSelectedRowsForOrdering());
            break;

        case Operation::RenameGroup:
        {
            const QModelIndexList selection = getSelectedRows();
            if (selection.isEmpty())
            {
                break;
            }

            const PageGroupItem* item = m_model->getItem(selection.front());
            const QString currentName = item ? m_model->getItemDisplayText(item) : QString();
            bool ok = false;
            const QString name = QInputDialog::getText(this, tr("Rename Item or Group"), tr("Display name"), QLineEdit::Normal, currentName, &ok);
            if (ok)
            {
                m_model->renameItems(selection, name.trimmed());
            }
            break;
        }

        case Operation::Properties:
            showItemProperties();
            break;

        case Operation::CropPages:
            cropPages();
            break;

        case Operation::SaveWorkspace:
            saveWorkspace();
            break;

        case Operation::OpenWorkspace:
            openWorkspace();
            break;

        case Operation::SaveCheckpoint:
            saveCheckpoint();
            break;

        case Operation::LoadCheckpoint:
            loadCheckpoint();
            break;

        case Operation::Unite:
        case Operation::Separate:
        case Operation::SeparateGrouped:
        {
            PageItemModel::AssembleMode assembleMode = PageItemModel::AssembleMode::Unite;

            switch (operation)
            {
                case Operation::Unite:
                    assembleMode = PageItemModel::AssembleMode::Unite;
                    break;

                case Operation::Separate:
                    assembleMode = PageItemModel::AssembleMode::Separate;
                    break;

                case Operation::SeparateGrouped:
                    assembleMode = PageItemModel::AssembleMode::SeparateGrouped;
                    break;

                default:
                    Q_ASSERT(false);
            }

            QString assembleModeText;
            switch (assembleMode)
            {
                case PageItemModel::AssembleMode::Unite:
                    assembleModeText = tr("United document");
                    break;
                case PageItemModel::AssembleMode::Separate:
                    assembleModeText = tr("Separate documents");
                    break;
                case PageItemModel::AssembleMode::SeparateGrouped:
                    assembleModeText = tr("Grouped documents");
                    break;
                default:
                    Q_ASSERT(false);
                    break;
            }

            std::vector<std::vector<pdf::PDFDocumentManipulator::AssembledPage>> assembledDocuments = m_model->getAssembledPages(assembleMode);

            // Check we have something to process
            if (assembledDocuments.empty())
            {
                QMessageBox::critical(this, tr("Error"), tr("No documents to assemble."));
                break;
            }

            std::vector<QString> assembledDocumentGroupNames;
            switch (assembleMode)
            {
                case PageItemModel::AssembleMode::Unite:
                    assembledDocumentGroupNames.emplace_back();
                    break;

                case PageItemModel::AssembleMode::Separate:
                    for (const PageGroupItem& item : m_model->getPageGroupItems())
                    {
                        const QString groupName = m_model->getItemDisplayText(&item);
                        for (size_t i = 0; i < item.groups.size(); ++i)
                        {
                            assembledDocumentGroupNames.push_back(groupName);
                        }
                    }
                    break;

                case PageItemModel::AssembleMode::SeparateGrouped:
                    for (const PageGroupItem& item : m_model->getPageGroupItems())
                    {
                        assembledDocumentGroupNames.push_back(m_model->getItemDisplayText(&item));
                    }
                    break;
            }
            if (assembledDocumentGroupNames.size() < assembledDocuments.size())
            {
                assembledDocumentGroupNames.resize(assembledDocuments.size());
            }

            exportAssembledDocuments(std::move(assembledDocuments), assembleModeText, std::move(assembledDocumentGroupNames));

            break;
        }

        case Operation::Split:
            splitDocuments();
            break;

        case Operation::InsertImage:
        {
            QStringList filters;
            for (const QByteArray& imageFormat : QImageReader::supportedImageFormats())
            {
                filters << QString::fromLatin1(imageFormat).toLower();
            }
            QString filter = tr("Images (*.%1)").arg(filters.join(" *."));
            QStringList fileNames = QFileDialog::getOpenFileNames(this, tr("Select Image(s)"), m_settings.directory, filter, nullptr);

            if (!fileNames.isEmpty())
            {
                QModelIndexList indexes = getSelectedRows();
                QModelIndex insertIndex = !indexes.isEmpty() ? indexes.front() : QModelIndex();

                for (const QString& fileName : fileNames)
                {
                    if (m_model->insertImage(fileName, insertIndex) != -1)
                    {
                        m_settings.directory = QFileInfo(fileName).absolutePath();
                        addRecentSourceFile(fileName);
                    }
                    insertIndex = insertIndex.sibling(insertIndex.row() + 1, insertIndex.column());
                }
            }
            break;
        }

        case Operation::InsertPDF:
        {
            QStringList fileNames = QFileDialog::getOpenFileNames(this, tr("Select PDF document(s)"), m_settings.directory, tr("PDF document (*.pdf)"));

            if (!fileNames.isEmpty())
            {
                QModelIndexList indexes = getSelectedRows();
                QModelIndex insertIndex = !indexes.isEmpty() ? indexes.front() : QModelIndex();
                const int insertRow = insertIndex.isValid() ? insertIndex.row() + 1 : m_model->rowCount(QModelIndex());
                addSourceFiles(fileNames, insertRow);
            }
            break;
        }

        case Operation::InsertPDFPages:
        {
            QString fileName = QFileDialog::getOpenFileName(this, tr("Select PDF document"), m_settings.directory, tr("PDF document (*.pdf)"));
            if (fileName.isEmpty())
            {
                break;
            }

            QFileInfo fileInfo(fileName);
            m_settings.directory = fileInfo.dir().absolutePath();

            auto queryPassword = [this, &fileInfo](bool* ok)
            {
                *ok = false;
                return QInputDialog::getText(this, tr("Encrypted document"), tr("Enter password to access document '%1'").arg(fileInfo.fileName()), QLineEdit::Password, QString(), ok);
            };

            pdf::PDFDocumentReader reader(nullptr, qMove(queryPassword), true, false);
            pdf::PDFDocument document = reader.readFromFile(fileName);

            if (reader.getReadingResult() != pdf::PDFDocumentReader::Result::OK)
            {
                if (reader.getReadingResult() == pdf::PDFDocumentReader::Result::Failed)
                {
                    QMessageBox::critical(this, tr("Error"), reader.getErrorMessage());
                }
                break;
            }

            const pdf::PDFSecurityHandler* securityHandler = document.getStorage().getSecurityHandler();
            if (!securityHandler->isAllowed(pdf::PDFSecurityHandler::Permission::Assemble) &&
                !securityHandler->isAllowed(pdf::PDFSecurityHandler::Permission::Modify))
            {
                if (!confirmProtectedDocument(fileInfo.fileName()))
                {
                    break;
                }
            }

            const pdf::PDFInteger pageCount = document.getCatalog()->getPageCount();
            PDFPageImportDialog dialog(fileName, pageCount, this);
            if (dialog.exec() != QDialog::Accepted)
            {
                break;
            }
            const std::vector<pdf::PDFInteger> pages = dialog.getPages();

            QModelIndexList indexes = getSelectedRows();
            QModelIndex insertIndex = !indexes.isEmpty() ? indexes.front() : QModelIndex();
            if (m_model->insertDocument(fileName, qMove(document), insertIndex, pages) == -1)
            {
                QMessageBox::critical(this, tr("Error"), tr("Document '%1' is already in the workspace.").arg(fileInfo.fileName()));
            }
            else
            {
                addRecentSourceFile(fileName);
            }
            break;
        }

        case Operation::ReplaceSelection:
        {
            QModelIndexList indexes = getSelectedRows();

            if (indexes.isEmpty())
            {
                // Jakub Melka: we have nothing to do, selection is empty
                return;
            }

            QString fileName = QFileDialog::getOpenFileName(this, tr("Select PDF document"), m_settings.directory, tr("PDF document (*.pdf)"));
            if (!fileName.isEmpty())
            {
                insertDocument(fileName, indexes.back());
                m_model->removeSelection(indexes);
            }
            break;
        }

        case Operation::InvertSelection:
        {
            QItemSelection selection = ui->documentItemsView->selectionModel()->selection();
            ui->documentItemsView->selectAll();
            ui->documentItemsView->selectionModel()->select(selection, QItemSelectionModel::Deselect);
            break;
        }

        case Operation::RegroupReversed:
        {
            QModelIndexList indexes = getSelectedRows();
            m_model->regroupReversed(indexes);
            break;
        }

        case Operation::RegroupEvenOdd:
        {
            QModelIndexList indexes = getSelectedRows();
            m_model->regroupEvenOdd(indexes);
            break;
        }

        case Operation::RegroupPaired:
        {
            QModelIndexList indexes = getSelectedRows();
            m_model->regroupPaired(indexes);
            break;
        }

        case Operation::RegroupOutline:
        {
            QModelIndexList indexes = getSelectedRows();

            if (!indexes.isEmpty())
            {
                PageItemModel::SelectionInfo selectionInfo = m_model->getSelectionInfo(indexes);
                const std::map<int, DocumentItem>& documents = m_model->getDocuments();

                auto it = documents.find(selectionInfo.firstDocumentIndex);
                if (it != documents.end())
                {
                    const pdf::PDFDocument* document = &it->second.document;
                    SelectOutlineToRegroupDialog dialog(document, this);

                    if (dialog.exec() == SelectOutlineToRegroupDialog::Accepted)
                    {
                        std::vector<pdf::PDFInteger> breakPageIndices;
                        std::vector<const pdf::PDFOutlineItem*> outlineItems = dialog.getSelectedOutlineItems();

                        for (const pdf::PDFOutlineItem* item : outlineItems)
                        {
                            pdf::PDFInteger pageIndex = 0;
                            if (resolveOutlinePageIndex(document, item, &pageIndex))
                            {
                                breakPageIndices.push_back(pageIndex);
                            }
                        }

                        std::sort(breakPageIndices.begin(), breakPageIndices.end());
                        breakPageIndices.erase(std::unique(breakPageIndices.begin(), breakPageIndices.end()), breakPageIndices.end());

                        m_model->regroupOutline(indexes, breakPageIndices);
                    }
                }
            }

            break;
        }

        case Operation::RegroupAlternatingPages:
        {
            QModelIndexList indexes = getSelectedRows();
            m_model->regroupAlternatingPages(indexes, false);
            break;
        }

        case Operation::RegroupAlternatingPagesReversed:
        {
            QModelIndexList indexes = getSelectedRows();
            m_model->regroupAlternatingPages(indexes, true);
            break;
        }

        default:
        {
            Q_ASSERT(false);
            break;
        }
    }

    updateActions();
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event)
{
    const QMimeData* mimeData = event->mimeData();
    if (!isWorkspaceExternalDrop(mimeData))
    {
        return;
    }

    int unsupportedCount = 0;
    const int supportedCount = getSupportedWorkspaceDropUrls(mimeData, &unsupportedCount).size() + (mimeData->hasImage() ? 1 : 0);
    if (supportedCount > 0)
    {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
    else
    {
        statusBar()->showMessage(tr("Unsupported files cannot be inserted."), 3000);
        event->ignore();
    }
}

void MainWindow::dropEvent(QDropEvent* event)
{
    event->ignore();

    const QMimeData* mimeData = event->mimeData();
    if (isWorkspaceExternalDrop(mimeData))
    {
        const int insertSourceRow = m_model->rowCount(QModelIndex());
        if (dropWorkspaceExternalMimeData(mimeData, insertSourceRow))
        {
            event->setDropAction(Qt::CopyAction);
            event->accept();
        }
    }
}

}   // namespace pdfpagemaster
