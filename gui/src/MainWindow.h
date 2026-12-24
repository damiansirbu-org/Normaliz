#pragma once

#include <QMainWindow>
#include <QFutureWatcher>
#include <QString>
#include <QStringList>
#include <QElapsedTimer>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class QPlainTextEdit;
class QAction;
class QCheckBox;
class QRadioButton;
class QCloseEvent;
class QLabel;
class QTimer;
class QComboBox;
class QSpinBox;
class QTabWidget;
struct LiveLog;

// Layout as in jNormaliz: one tabbed panel (Input / Output / Console / Options)
// under the menus and a run toolbar; the Input tab holds the .in editor and a
// collapsible computation-goal panel. Every run option maps to its normaliz
// command-line flag and goes through libnormaliz's own OptionsHandler, in the
// order normaliz.cpp uses, so the GUI accepts exactly what the CLI accepts.
// Computation runs off the GUI thread (QtConcurrent); libnormaliz exceptions are
// caught in the worker and never reach the Qt event loop. The engine's verbose
// log streams live into the Console tab.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

    // Headless test/batch hook (hidden `--run <in> <out> [flags]` in main.cpp):
    // parse `inputText`, compute with the given normaliz command-line flags plus
    // the goals named in the text, and return the rendered Output text - the
    // exact worker path the Run action uses, without a window. `console`, if
    // given, receives the Console tab's log of the run.
    static std::string runHeadless(const std::string& inputText, const std::vector<std::string>& flags,
                                   std::string* console = nullptr);

    // The pairs among `flags` that libnormaliz refuses together; the Run action
    // names them in its refusal (also the hidden `--conflicts <out> [flags]`).
    static std::vector<std::pair<std::string, std::string>> conflictingFlags(const std::vector<std::string>& flags);

    // Demo/screenshot hook: load input, run the real compute path, screenshot
    // the Output tab and quit. Used by main.cpp's hidden --demo flag.
    void demoShot(const QString& inputText, const QString& pngPath);
    void showTab(int index);   // screenshot hook: bring tab 0..3 to the front

protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;   // Ctrl+wheel zoom

private slots:
    void startCompute();
    void stopCompute();
    void computeFinished();
    void newFile();
    void openFile();
    void closeFile();
    void saveFile();
    void saveFileAs();
    void printCurrent();

private:
    // A run: the normaliz command-line flags built from the controls (without
    // the program name and project) and the thread limit, passed by value to
    // the worker thread.
    struct Request { std::vector<std::string> flags; int threads = 0; };
    struct Result { bool ok = false; bool stopped = false; std::string text; std::string console; };
    // Worker thread. Parses the .in text and computes; catches every exception.
    // `live` (may be null) receives the verbose log as it is written.
    static Result runCompute(std::string inputText, Request req, std::shared_ptr<LiveLog> live);

    void buildMenu();
    void buildToolbar();
    QWidget* buildOptionsTab();
    void updateTitle();
    bool maybeSave();
    bool busyGuard();   // true (and refuses) if a computation is running
    std::vector<std::string> currentFlags() const;
    void setFontSize(int pt);
    void drainConsole();

    QPlainTextEdit* input_;
    QPlainTextEdit* output_;
    QPlainTextEdit* console_;
    QTabWidget* tabs_;
    QAction* runAct_;
    QAction* stopAct_;
    std::vector<QCheckBox*> cbGoals_;      // parallel to the goal table
    std::vector<QComboBox*> variantBoxes_; // parallel to the variant table (Automatic/Force/Block)
    std::vector<QCheckBox*> cbFlags_;      // parallel to the flag table
    QComboBox* algoCombo_;
    QComboBox* precCombo_;
    QCheckBox* ignoreCb_;
    QComboBox* filesCombo_;
    QSpinBox* threadsSpin_;
    QSpinBox* fontSpin_;
    QRadioButton* backendLocal_;
    QRadioButton* backendRemote_;
    QLabel* elapsedLabel_;
    QLabel* memLabel_;
    QLabel* runningLabel_;
    QTimer* tick_;
    QTimer* memTick_;
    QElapsedTimer elapsed_;
    QString currentPath_;
    std::shared_ptr<LiveLog> live_;
    QFutureWatcher<Result> watcher_;
};
