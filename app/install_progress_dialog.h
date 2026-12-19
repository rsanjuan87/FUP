#ifndef INSTALL_PROGRESS_DIALOG_H
#define INSTALL_PROGRESS_DIALOG_H

#include <QDialog>
#include <QHash>
#include <QString>

class QLabel;
class ProgressStrip;
class QPushButton;
class QTimer;
class QVBoxLayout;

/// Window that shows every app being installed on a phone: waiting, installing (busy bar), installed
/// or failed with the reason. It opens by itself when a job is added, stays on top of the other FUP
/// windows without taking focus, and closes a few seconds after the last job when all went well.
/// A failure stays until the user closes it. Everything shown is plain text.
class InstallProgressDialog : public QDialog
{
    Q_OBJECT
public:
    explicit InstallProgressDialog(QWidget *parent = nullptr);

    /// Adds a row in the "waiting" state and shows the window. Returns the id of the row.
    int addJob(const QString &fileName, const QString &deviceName);
    void setRunning(int id);
    /// "push" with a percentage (determinate bar), "build" or "install" (busy bar).
    void setStage(int id, const QString &stage, int percent);
    /// `error` is the reason in plain words, `code` the raw code, and `details` the full output of the
    /// tool (shown under "View details"). All of them are only used when not ok.
    void setFinished(int id, bool ok, const QString &error, const QString &code, const QString &details = QString());

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    bool alertLook = false;    ///< macOS: the look of the system alert (rounded card, icon, full-width button)
    class MacMaterial *material = nullptr;
    void bringToFront();
    /// Sizes the list to its rows (up to a limit, then it scrolls) and the window to the list, so there
    /// is no empty space under a single row.
    void fitHeight();
    class QScrollArea *scrollArea = nullptr;
    struct Row {
        QWidget *widget = nullptr;
        QLabel *state = nullptr;     ///< Glyph: waiting, installed, failed.
        QLabel *title = nullptr;
        QLabel *message = nullptr;
        ProgressStrip *bar = nullptr;
        QWidget *detailBox = nullptr;     ///< "View details" button, text and "Copy" (failures only)
        bool failed = false;
        bool finished = false;
    };

    void refreshSummary();
    void scheduleAutoClose();

    QVBoxLayout *rows = nullptr;
    QLabel *summary = nullptr;
    QPushButton *closeButton = nullptr;
    QTimer *closeTimer = nullptr;
    QHash<int, Row> byId;
    int nextId = 1;
};

#endif // INSTALL_PROGRESS_DIALOG_H
