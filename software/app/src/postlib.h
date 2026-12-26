// POST code library (REQUESTS R54, format = decision 31): a folder of BIOS reference PDFs, each with a same-name CSV
//   <name>.pdf, <name>.csv (code,meaning,page; '#' header lines vendor / bios / port), optional <name>_beeps.csv
//   (pattern,meaning,page). The CSV drives the decoder; the PDF is shown in the built-in viewer (Qt PDF) at the page.
#pragma once
#include <QDialog>
#include <QMap>
#include <QPair>
#include <QString>
#include <QVector>

struct PostRef {
    QString base, pdf, csv, beeps;            // absolute paths ("" = missing)
    QString vendor, bios, port;
    QString section;                          // multi-section guide: the section heading (page lookup in the PDF)
    QMap<int, QPair<QString, int>> codes;     // code -> (meaning, page; 0 = look it up in the PDF / none)
    QMap<int, QString> detail;                // code -> full text with all sources (tooltip)
    QMap<QString, QPair<QString, int>> beepCodes;   // key as the beep decoder makes it: 1L2S, 3S or 1-3-4-1
    QString key() const { return base + "|" + section; }
    QString title() const;
};

class PostLibrary {
public:
    static QString defaultFolder();
    static QString folder();                  // from settings, default Documents/ATX OVP/post-codes
    static void setFolder(const QString &f);
    static QVector<PostRef> scan(const QString &folder);
    static bool loadCsv(PostRef &r);
    // Multi-section guide CSV ("Section,Col1,..." - one file, several vendor tables + beep tables, source tags like
    // "PCA p.7"): one PostRef per code section, beep sections attached by vendor name.
    static QVector<PostRef> loadGuide(const QString &csvPath, const QString &pdfPath);
    static QString beepKey(QString text);    // "1 long 2 short" -> 1L2S, "1S-3S-4S" -> 1-3-4, "1-1-2-3" kept
    // Draft table from a text-based PDF: lines that start with a hex code. Returns the CSV text (empty = none found).
    static QString extractDraft(const QString &pdfPath, int *found);
};

class QListWidget;
class QTableWidget;
class QLabel;
class QPushButton;
class QStackedWidget;
class QPdfDocument;
class QPdfView;

class PostLibraryDialog : public QDialog {
    Q_OBJECT
public:
    explicit PostLibraryDialog(QWidget *parent = nullptr);
    void showCode(const QString &base, int code);   // select a reference and jump the PDF to that code's page
    QString currentBase() const;   // PostRef::key() of the selected entry

signals:
    void useForDecoding(const PostRef &ref);

private:
    void rescan();
    void select(int row);
    void openPage(int page);
    int findPage(const PostRef &r, int code);   // multi-section guide: section heading, then the code line
    QStringList pageText_;
    QString pageTextPdf_;
    QVector<PostRef> refs_;
    QListWidget *list_ = nullptr;
    QTableWidget *codes_ = nullptr;
    QLabel *folderLbl_ = nullptr, *info_ = nullptr;
    QPushButton *useBtn_ = nullptr, *extractBtn_ = nullptr, *openBtn_ = nullptr;
    QStackedWidget *viewStack_ = nullptr;
    QPdfDocument *doc_ = nullptr;
    QPdfView *view_ = nullptr;
};
