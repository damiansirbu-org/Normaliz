#include "MainWindow.h"

#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QScrollArea>
#include <QFrame>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QCheckBox>
#include <QRadioButton>
#include <QLabel>
#include <QSpinBox>
#include <QTabWidget>
#include <QStatusBar>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QInputDialog>
#include <QKeySequence>
#include <QStringList>
#include <QTextDocument>
#include <QMessageBox>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QUrl>
#include <QTimer>
#include <QToolBar>
#include <QComboBox>
#include <QApplication>
#include <QFont>
#include <QPrinter>
#include <QPrintDialog>
#include <QTemporaryDir>
#include <QDir>
#include <QFileInfoList>
#include <QSplitter>
#include <QSettings>
#include <QDateTime>
#include <QEvent>
#include <QWheelEvent>
#include <QScrollBar>
#include <QTextCursor>
#include <QtConcurrent>

#include <sstream>
#include <fstream>
#include <cstdio>
#include <vector>
#include <map>
#include <iostream>
#include <algorithm>
#include <mutex>
#include <memory>
#include <streambuf>
#ifdef _OPENMP
#include <omp.h>
#endif

// FLINT >= 3.1 (pulled in through e-antic) declares `typedef mp_limb_t ulong`,
// which is unsigned long long on 64-bit Windows, while Qt declares
// `typedef unsigned long ulong`: the two clash in this file. Rename FLINT's for
// the duration of the engine headers; types (and so linking) are unchanged, and
// on LP64 platforms both were the same type anyway.
#define ulong flint_ulong
#include "libnormaliz/cone.h"
#include "libnormaliz/input.h"
#include "libnormaliz/input_type.h"
#include "libnormaliz/output.h"
#include "libnormaliz/HilbertSeries.h"
#include "libnormaliz/normaliz_exception.h"
#include "libnormaliz/general.h"
#undef ulong

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <psapi.h>
#elif defined(__linux__)
#  include <cstdio>
#  include <unistd.h>
#endif

using namespace libnormaliz;

#ifndef NMZ_GUI_VERSION
#  define NMZ_GUI_VERSION "dev"
#endif

// Text the worker has logged but the Console tab has not shown yet. The worker
// appends under the mutex; the GUI thread drains it on its 100 ms tick, so the
// log appears while the computation runs (as jNormaliz's console did), and a
// flood of lines costs one widget update per tick, not one per line.
struct LiveLog {
    std::mutex m;
    std::string pending;
};

namespace {

// Stream buffer behind the engine's verbose and error streams: keeps the whole
// log (for Result.console and the headless hooks) and forwards every byte to the
// LiveLog. Locked because libnormaliz may write from OpenMP threads.
class LogBuf : public std::streambuf {
public:
    explicit LogBuf(std::shared_ptr<LiveLog> live) : live_(std::move(live)) {}
    std::string all() { std::lock_guard<std::mutex> g(m_); return all_; }
protected:
    int overflow(int c) override {
        if (c != traits_type::eof()) {
            const char ch = static_cast<char>(c);
            xsputn(&ch, 1);
        }
        return c;
    }
    std::streamsize xsputn(const char* s, std::streamsize n) override {
        std::lock_guard<std::mutex> g(m_);
        all_.append(s, static_cast<size_t>(n));
        if (live_) {
            std::lock_guard<std::mutex> lg(live_->m);
            live_->pending.append(s, static_cast<size_t>(n));
        }
        return n;
    }
private:
    std::mutex m_;
    std::string all_;
    std::shared_ptr<LiveLog> live_;
};

// RAII: send libnormaliz verbose and error output to the Console log, and
// restore the previous state (even on exception) so no dangling stream remains.
// Must be in place BEFORE the Cone is constructed: a Cone copies the global
// verbose flag in its constructor (cone.cpp:2169), so a Cone built earlier runs
// silent. The error stream is captured too: the engine prints "ERROR: ..."
// details to errorOutput() before throwing, and this app has no console for cerr.
struct VerboseCapture {
    bool old_;
    explicit VerboseCapture(std::ostream& s) {
        old_ = setVerboseDefault(true);
        setVerboseOutput(s);
        setErrorOutput(s);
    }
    ~VerboseCapture() {
        setVerboseDefault(old_);
        setVerboseOutput(std::cout);
        setErrorOutput(std::cerr);
    }
};

// Resident memory of this process, for the status-bar gauge (empty on macOS).
QString processMemoryText() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
        return QString("Mem: %1 MB").arg(pmc.WorkingSetSize / (1024 * 1024));
    return QString();
#elif defined(__linux__)
    long rssPages = 0, totalPages = 0;
    if (FILE* f = std::fopen("/proc/self/statm", "r")) {
        if (std::fscanf(f, "%ld %ld", &totalPages, &rssPages) != 2) rssPages = 0;
        std::fclose(f);
    }
    long bytes = rssPages * sysconf(_SC_PAGESIZE);
    return QString("Mem: %1 MB").arg(bytes / (1024 * 1024));
#else
    return QString();
#endif
}

// The computation goals offered as checkboxes in the UI, grouped as in the
// Normaliz manual (section 5.2). Each row becomes the flag --<ConeProperty name>.
// None is pre-ticked: with no goal at all (none ticked, none in the .in) the
// engine applies its own DefaultMode, exactly as the CLI does (normaliz.cpp:408,
// options.cpp:507). This is a convenience subset - any ConeProperty can also be
// requested by typing its name in the .in editor. Results are rendered in full by
// renderFullOutput(), so no per-goal formatter is needed.
struct GoalDef { ConeProperty::Enum prop; const char* label; const char* group; };
const std::vector<GoalDef>& goalTable() {
    static const std::vector<GoalDef> t = {
        {ConeProperty::DefaultMode,         "Default goals (DefaultMode)", "Default"},
        {ConeProperty::Rank,                "Rank",                  "Lattice data"},
        {ConeProperty::EmbeddingDim,        "Embedding dimension",   "Lattice data"},
        {ConeProperty::Grading,             "Grading",               "Lattice data"},
        {ConeProperty::Dehomogenization,    "Dehomogenization",      "Lattice data"},
        {ConeProperty::RecessionRank,       "Recession rank",        "Lattice data"},
        {ConeProperty::SupportHyperplanes,  "Support hyperplanes",   "Support hyperplanes and extreme rays"},
        {ConeProperty::ExtremeRays,         "Extreme rays",          "Support hyperplanes and extreme rays"},
        {ConeProperty::MaximalSubspace,     "Maximal subspace",      "Support hyperplanes and extreme rays"},
        {ConeProperty::HilbertBasis,        "Hilbert basis",         "Hilbert basis and lattice points"},
        {ConeProperty::ModuleGenerators,    "Module generators",     "Hilbert basis and lattice points"},
        {ConeProperty::Deg1Elements,        "Degree-1 elements",     "Hilbert basis and lattice points"},
        {ConeProperty::LatticePoints,       "Lattice points",        "Hilbert basis and lattice points"},
        {ConeProperty::NumberLatticePoints, "Number of lattice points", "Hilbert basis and lattice points"},
        {ConeProperty::HilbertSeries,       "Hilbert series",        "Enumerative data"},
        {ConeProperty::EhrhartSeries,       "Ehrhart series",        "Enumerative data"},
        {ConeProperty::Multiplicity,        "Multiplicity",          "Enumerative data"},
        {ConeProperty::Volume,              "Volume",                "Enumerative data"},
        {ConeProperty::ClassGroup,          "Class group",           "Class group"},
        {ConeProperty::TriangulationSize,   "Triangulation size",    "Triangulation"},
        {ConeProperty::Automorphisms,       "Automorphism group",    "Automorphism groups"},
        {ConeProperty::Integral,            "Integral (of polynomial)", "Weighted Ehrhart series and integrals"},
        {ConeProperty::VirtualMultiplicity, "Virtual multiplicity",  "Weighted Ehrhart series and integrals"},
        {ConeProperty::WeightedEhrhartSeries, "Weighted Ehrhart series", "Weighted Ehrhart series and integrals"},
        {ConeProperty::IsPointed,           "Is pointed",            "Boolean goals"},
        {ConeProperty::IsGorenstein,        "Is Gorenstein",         "Boolean goals"},
        {ConeProperty::IsDeg1ExtremeRays,   "Deg-1 extreme rays",    "Boolean goals"},
    };
    return t;
}

// The main algorithm (toolbar). At most one of these may be set
// (cone_property.cpp:974-986); "Automatic" leaves the choice to Normaliz.
struct AlgoDef { const char* label; const char* prop; const char* tip; };
const std::vector<AlgoDef>& algoTable() {
    static const std::vector<AlgoDef> t = {
        {"Automatic", "", "Normaliz chooses the algorithm from the input"},
        {"Primal (-P)", "PrimalMode", "Triangulation-based primal algorithm; blocks the dual algorithm"},
        {"Dual (-d)", "DualMode", "Dual algorithm (pair completion), usually better for constraint input; "
                                  "includes Hilbert basis unless degree-1 elements are asked for"},
        {"Project-and-lift (-j)", "Projection", "Project-and-lift for lattice points in polytopes "
                                                "(the default choice for that task)"},
        {"Project-and-lift, floating point (-J)", "ProjectionFloat",
         "Project-and-lift with floating point arithmetic"},
        {"Approximation (-r)", "Approximate", "Approximation of rational polytopes followed by triangulation"},
    };
    return t;
}

// Algorithmic variants Normaliz lets the user force or block (manual 5.4).
// Options tab, one Automatic / Force / Block box each.
struct VariantDef { const char* label; const char* force; const char* block; const char* tip; };
const std::vector<VariantDef>& variantTable() {
    static const std::vector<VariantDef> t = {
        {"Bottom decomposition", "BottomDecomposition", "NoBottomDec",
         "-b / -o: optimal triangulation by bottom decomposition in the primal algorithm (manual 5.4.3)"},
        {"Descent in the face lattice", "Descent", "NoDescent",
         "-F: multiplicity / volume by descent in the face lattice (manual 5.4.4)"},
        {"Signed decomposition", "SignedDec", "NoSignedDec",
         "Multiplicity / volume / integral by signed decomposition (manual 5.4.4)"},
        {"Symmetrization", "Symmetrize", "NoSymmetrization",
         "-Y: multiplicity / Hilbert series via symmetrization (manual 5.4.5)"},
    };
    return t;
}

// Single on/off algorithmic options (manual 5.3, 5.4). Options tab checkboxes.
struct FlagDef { const char* prop; const char* label; const char* tip; };
const std::vector<FlagDef>& flagTable() {
    static const std::vector<FlagDef> t = {
        {"KeepOrder", "Keep input order (-k)",
         "Insert generators / inequalities in input order; also blocks bottom decomposition (manual 5.4.3)"},
        {"NoProjection", "Block project-and-lift", "Do not use project-and-lift for lattice points (manual 5.4.2)"},
        {"NoLLL", "No LLL reduction", "Project-and-lift without LLL reduced coordinates (manual 5.4.2)"},
        {"NoRelax", "No relaxation", "Project-and-lift without relaxation (manual 5.4.2)"},
        {"NoCoarseProjection", "No coarse projection", "Block coarse projection for positive systems (manual 5.4.2)"},
        {"NoPatching", "No patching", "Block the patching variant of project-and-lift (manual 5.4.2)"},
        {"NoSubdivision", "No subdivision of simplicial cones", "Block subdivision (manual 5.4.6)"},
        {"ExploitIsosMult", "Exploit isomorphism types (with Descent)",
         "Descent using isomorphism types of faces (manual 5.4.4)"},
        {"FixedPrecision", "Fixed precision (signed decomposition)",
         "Fixed precision for multiplicity / integral by signed decomposition (manual 5.4.4)"},
        {"NoGradingDenom", "Keep the grading (no grading denominator)",
         "Do not divide the grading by its denominator (manual 5.4.7)"},
        {"GradingIsPositive", "Grading is positive", "The user guarantees the grading is positive (manual 5.4.7)"},
    };
    return t;
}

// How a run flag reads in the window: the control's label, where it sits and
// the flag itself. Used to name the options a refusal is about.
QString describeFlag(const std::string& flag) {
    const QString f = QString::fromStdString(flag);
    for (const GoalDef& g : goalTable())
        if (flag == "--" + toString(g.prop))
            return QString("%1 (Input tab, goals, %2)").arg(QString(g.label), f);
    for (const AlgoDef& a : algoTable())
        if (*a.prop && flag == std::string("--") + a.prop)
            return QString("Algorithm: %1 (toolbar, %2)").arg(QString(a.label), f);
    if (flag == "--BigInt")
        return QString("Precision: Infinite (toolbar, %1)").arg(f);
    for (const VariantDef& v : variantTable()) {
        if (flag == std::string("--") + v.force)
            return QString("%1: Force (Options tab, %2)").arg(QString(v.label), f);
        if (flag == std::string("--") + v.block)
            return QString("%1: Block (Options tab, %2)").arg(QString(v.label), f);
    }
    for (const FlagDef& d : flagTable())
        if (flag == std::string("--") + d.prop)
            return QString("%1 (Options tab, %2)").arg(QString(d.label), f);
    return f;
}

// Algebraic (real embedded number field) input runs on Cone<renf_elem_class>,
// where only part of the goals make sense. Ask the engine's own check
// (ConeProperties::check_Q_permissible, the one Cone::compute enforces) per
// property instead of keeping a hand-written whitelist - the hand-kept list
// used to drop goals the engine does support on renf (LatticePoints,
// Triangulation, Automorphisms, ModuleGenerators, EuclideanVolume, ...).
bool renfApplicable(ConeProperty::Enum p) {
    ConeProperties one;
    one.set(p);
    std::ostringstream mute;   // the check prints the offender before throwing
    std::ostream& prev = errorOutput();   // the Console log while a run captures it
    setErrorOutput(mute);
    bool ok = true;
    try {
        one.check_Q_permissible(true);
    } catch (const BadInputException&) {
        ok = false;
    }
    setErrorOutput(prev);
    return ok;
}

// Extra input (add_inequalities / add_cone / ...) is stripped before the Cone
// is built and applied after the main computation via modifyCone, exactly as
// the CLI does (extract_additional_input in normaliz.cpp). Left in place, the
// Cone constructor silently ignores it and the result differs from the CLI.
template <class Number>
InputMap<Number> extractAdditionalInput(InputMap<Number>& input) {
    static const std::pair<Type::InputType, Type::InputType> moves[] = {
        {Type::add_inequalities, Type::inequalities},
        {Type::add_equations, Type::equations},
        {Type::add_inhom_inequalities, Type::inhom_inequalities},
        {Type::add_inhom_equations, Type::inhom_equations},
        {Type::add_cone, Type::cone},
        {Type::add_subspace, Type::subspace},
        {Type::add_vertices, Type::vertices},
    };
    InputMap<Number> add;
    for (const auto& m : moves) {
        auto it = input.find(m.first);
        if (it != input.end()) {
            add[m.second] = it->second;
            input.erase(it);
        }
    }
    return add;
}

// Thread limit for a run; 0 = auto. set_thread_limit is sticky in the engine
// (parallelization_set stays true), so going back to auto must restore the
// engine's own default cap explicitly - otherwise the last explicit value
// silently persists for the rest of the session.
void applyThreadLimit(int threads) {
    // Captured on the first run, before anything called omp_set_num_threads.
    static const int autoLimit =
#ifdef _OPENMP
        std::min(omp_get_max_threads(), default_thread_limit);
#else
        default_thread_limit;
#endif
    static bool everSet = false;
    if (threads > 0) {
        set_thread_limit(threads);
        everSet = true;
    }
    else if (everSet) {
        set_thread_limit(autoLimit);
        everSet = false;
    }
}

// Render the complete Normaliz result the same way the CLI writes the .out file,
// so every computed property shows. The Output class only writes to files, so
// render into a fresh QTemporaryDir (system temp via QDir::tempPath -> TMPDIR /
// GetTempPath, valid on all three platforms) and read everything back:
//  - a unique directory per run: two GUI instances cannot collide;
//  - write_files also emits side files for some properties (.tri/.tgn for
//    Triangulation, .aut for Automorphisms, .fac, .dec, fusion files, ...);
//    they are appended to the text so the data is actually visible, and the
//    directory (RAII) removes every file even if write_files throws.
// The output-file choice of the Options tab (-f / -a) reaches Output through the
// engine's own OptionsHandler::applyOutputOptions, as in normaliz.cpp:406. That
// call requires a project name and names the writer after it (options.h:329-333),
// so the worker creates the directory first and passes <dir>/result as the
// project on the flag list (see runCompute).
template <class Integer>
std::string renderFullOutput(Cone<Integer>& cone, renf_class_ptr nf, OptionsHandler& options,
                             const QString& dir) {
    const QString base = dir + "/result";
    Output<Integer> Out;
    Out.set_name(std::string(base.toLocal8Bit().constData()));
    options.applyOutputOptions(Out);   // sets the name to the same project base
    Out.set_write_out(true);
    Out.set_renf(nf);            // no-op when nf is null (rational input)
    Out.setCone(cone);
    Out.write_files();

    std::string text;
    QFile outFile(base + ".out");
    if (outFile.open(QIODevice::ReadOnly))
        text = outFile.readAll().toStdString();

    // Side files (everything except result.out), e.g. the triangulation itself.
    const QFileInfoList side = QDir(dir).entryInfoList(QDir::Files, QDir::Name);
    for (const QFileInfo& fi : side) {
        if (fi.fileName() == "result.out")
            continue;
        QFile f(fi.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly))
            continue;
        text += "\n==================== additional output (";
        text += fi.fileName().toStdString();
        text += ") ====================\n";
        text += f.readAll().toStdString();
    }
    if (text.empty())
        text = "Error: the computation produced no output.";
    return text;
}

}  // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    live_ = std::make_shared<LiveLog>();

    // One tabbed panel fills the window, as in jNormaliz: the user switches
    // between Input, Output, Console and Options instead of seeing them crammed
    // on one screen.
    tabs_ = new QTabWidget();
    tabs_->setDocumentMode(true);

    // Input tab: the .in editor and, beside it, the computation-goal panel. The
    // splitter lets the goal panel be narrowed or collapsed to give the editor
    // the whole tab.
    input_ = new QPlainTextEdit();
    input_->setPlainText("amb_space 2\ncone 2\n1 3\n2 1");

    auto* goalsPanel = new QWidget();
    auto* gLay = new QVBoxLayout(goalsPanel);
    gLay->setContentsMargins(8, 0, 0, 0);
    auto* goalsLabel = new QLabel("Computation goals");
    goalsLabel->setObjectName("sectionLabel");
    gLay->addWidget(goalsLabel);

    // The goal checkboxes live in a scroll area (there are many), under the
    // group headings of the manual.
    auto* goalsScroll = new QScrollArea();
    goalsScroll->setWidgetResizable(true);
    goalsScroll->setFrameShape(QFrame::NoFrame);
    goalsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* goalsInner = new QWidget();
    auto* giLay = new QVBoxLayout(goalsInner);
    giLay->setContentsMargins(0, 0, 0, 0);
    const char* lastGroup = nullptr;
    for (const GoalDef& gd : goalTable()) {
        if (!lastGroup || std::string(lastGroup) != gd.group) {
            auto* h = new QLabel(gd.group);
            h->setObjectName("groupLabel");
            h->setWordWrap(true);
            QFont hf = h->font();
            hf.setBold(true);
            h->setFont(hf);
            giLay->addWidget(h);
            lastGroup = gd.group;
        }
        auto* cb = new QCheckBox(gd.label);
        cb->setToolTip(QString("--%1").arg(QString::fromStdString(toString(gd.prop))));
        giLay->addWidget(cb);
        cbGoals_.push_back(cb);
    }
    giLay->addStretch();
    goalsScroll->setWidget(goalsInner);
    gLay->addWidget(goalsScroll, 1);
    auto* goalsNote = new QLabel("No goal ticked and none in the input: Normaliz computes its default goals.");
    goalsNote->setWordWrap(true);
    gLay->addWidget(goalsNote);

    // Backend selector. Local (embedded libnormaliz) is the default and the only
    // implemented mode; Cloud (the distributed remote backend) is shown but
    // disabled - the architecture is in place, the implementation is WIP.
    // See gui/doc/architecture.md, section "Shared core (desktop and web)".
    auto* backendLabel = new QLabel("Backend");
    backendLabel->setObjectName("sectionLabel");
    gLay->addWidget(backendLabel);
    backendLocal_ = new QRadioButton("Local");
    backendLocal_->setChecked(true);
    backendLocal_->setToolTip("Compute in this application (embedded engine)");
    backendRemote_ = new QRadioButton("Cloud (WIP)");
    backendRemote_->setEnabled(false);
    backendRemote_->setToolTip("Distributed cloud backend - work in progress");
    gLay->addWidget(backendLocal_);
    gLay->addWidget(backendRemote_);

    auto* split = new QSplitter(Qt::Horizontal);
    split->addWidget(input_);
    split->addWidget(goalsPanel);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 1);
    split->setCollapsible(0, false);
    goalsPanel->setMinimumWidth(240);
    split->setSizes({580, 300});

    output_ = new QPlainTextEdit();
    output_->setReadOnly(true);
    console_ = new QPlainTextEdit();
    console_->setReadOnly(true);
    tabs_->addTab(split, "Input");
    tabs_->addTab(output_, "Output");
    tabs_->addTab(console_, "Console");
    tabs_->addTab(buildOptionsTab(), "Options");

    auto* central = new QWidget(this);
    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(8, 8, 8, 8);
    root->addWidget(tabs_);
    setCentralWidget(central);

    buildMenu();
    buildToolbar();

    runningLabel_ = new QLabel("Running");
    runningLabel_->setVisible(false);
    statusBar()->addPermanentWidget(runningLabel_);
    memLabel_ = new QLabel();
    statusBar()->addPermanentWidget(memLabel_);
    elapsedLabel_ = new QLabel("Elapsed: 0.0s");
    statusBar()->addPermanentWidget(elapsedLabel_);
    statusBar()->showMessage("Ready");
    tick_ = new QTimer(this);
    tick_->setInterval(100);
    memTick_ = new QTimer(this);
    memTick_->setInterval(1000);

    input_->document()->setModified(false);   // the preloaded example is not "unsaved"
    updateTitle();

    connect(&watcher_, &QFutureWatcher<Result>::finished, this, &MainWindow::computeFinished);
    connect(tick_, &QTimer::timeout, this, [this] {
        elapsedLabel_->setText(QString("Elapsed: %1s").arg(elapsed_.elapsed() / 1000.0, 0, 'f', 1));
        drainConsole();
    });
    connect(memTick_, &QTimer::timeout, this, [this] { memLabel_->setText(processMemoryText()); });
    memLabel_->setText(processMemoryText());
    memTick_->start();
    connect(input_->document(), &QTextDocument::modificationChanged,
            this, [this](bool) { updateTitle(); });

    // Font size: View menu, toolbar, Ctrl+wheel and the Options spinbox all go
    // through setFontSize; the size is remembered between sessions.
    for (QPlainTextEdit* w : {input_, output_, console_})
        w->viewport()->installEventFilter(this);
    setFontSize(QSettings("Normaliz", "Normaliz GUI").value("fontSize", 10).toInt());
}

// Options tab: the algorithmic variants of the manual (5.4), the input/output
// options jNormaliz had (Ignore, output files), threads and font size.
QWidget* MainWindow::buildOptionsTab() {
    auto* scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* inner = new QWidget();
    auto* lay = new QVBoxLayout(inner);

    auto* varBox = new QGroupBox("Algorithmic variants (Normaliz manual, section 5.4)");
    auto* varForm = new QFormLayout(varBox);
    for (const VariantDef& v : variantTable()) {
        auto* box = new QComboBox();
        box->addItems({"Automatic", QString("Force (%1)").arg(v.force), QString("Block (%1)").arg(v.block)});
        box->setToolTip(v.tip);
        varForm->addRow(QString(v.label) + ":", box);
        variantBoxes_.push_back(box);
    }
    for (const FlagDef& f : flagTable()) {
        auto* cb = new QCheckBox(f.label);
        cb->setToolTip(QString("%1 (--%2)").arg(f.tip, f.prop));
        varForm->addRow(cb);
        cbFlags_.push_back(cb);
    }
    lay->addWidget(varBox);

    auto* ioBox = new QGroupBox("Input and output");
    auto* ioForm = new QFormLayout(ioBox);
    ignoreCb_ = new QCheckBox("Ignore the computation goals set in the input file (-i)");
    ignoreCb_->setToolTip("Normaliz ignores the goals and options written in the .in file");
    ioForm->addRow(ignoreCb_);
    filesCombo_ = new QComboBox();
    filesCombo_->addItems({"Only .out", ".out .gen .inv .cst (-f)", "All output files (-a)"});
    filesCombo_->setToolTip("Which Normaliz output files are written; all are shown in the Output tab");
    ioForm->addRow("Output files:", filesCombo_);
    lay->addWidget(ioBox);

    auto* appBox = new QGroupBox("Application");
    auto* appForm = new QFormLayout(appBox);
    threadsSpin_ = new QSpinBox();
    threadsSpin_->setRange(0, 256);
    threadsSpin_->setValue(0);
    threadsSpin_->setToolTip("Maximum parallel threads; 0 = automatic (-x=<T>)");
    appForm->addRow("Max threads (0 = auto):", threadsSpin_);
    fontSpin_ = new QSpinBox();
    fontSpin_->setRange(6, 48);
    fontSpin_->setToolTip("Also View > Zoom In / Zoom Out (Ctrl+= / Ctrl+-) and Ctrl+mouse wheel");
    appForm->addRow("Font size:", fontSpin_);
    connect(fontSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, &MainWindow::setFontSize);
    lay->addWidget(appBox);

    auto* note = new QLabel(
        "The engine runs fully in process (libnormaliz with nauty, e-antic and CoCoALib). "
        "Every option here is the matching normaliz command-line flag; the Console shows the "
        "equivalent command line of each run. Besides the checkboxes, any ConeProperty can be "
        "requested by typing its name in the input editor; the complete Normaliz output is shown.");
    note->setWordWrap(true);
    lay->addWidget(note);
    lay->addStretch();
    scroll->setWidget(inner);
    return scroll;
}

// Toolbar as in jNormaliz: Run, Stop, the algorithm and the precision; plus a
// visible font-size control.
void MainWindow::buildToolbar() {
    QToolBar* tb = addToolBar("Run");
    tb->setMovable(false);
    tb->addAction(runAct_);
    tb->addAction(stopAct_);
    tb->addSeparator();
    tb->addWidget(new QLabel(" Algorithm: "));
    algoCombo_ = new QComboBox();
    for (const AlgoDef& a : algoTable()) {
        algoCombo_->addItem(a.label);
        algoCombo_->setItemData(algoCombo_->count() - 1, a.tip, Qt::ToolTipRole);
    }
    algoCombo_->setToolTip("Main algorithm (Normaliz manual 5.4.1-5.4.2); at most one can be chosen");
    tb->addWidget(algoCombo_);
    tb->addWidget(new QLabel("   Precision: "));
    precCombo_ = new QComboBox();
    precCombo_->addItems({"Automatic", "Infinite (BigInt, -B)"});
    precCombo_->setToolTip("Automatic: 64-bit integers, restarted with infinite precision on overflow. "
                           "BigInt: infinite precision from the start (manual 5.3)");
    tb->addWidget(precCombo_);
    tb->addSeparator();
    tb->addWidget(new QLabel(" Font: "));
    QAction* aSmaller = tb->addAction("A-", this, [this] { setFontSize(fontSpin_->value() - 1); });
    aSmaller->setToolTip("Smaller font (Ctrl+-)");
    QAction* aLarger = tb->addAction("A+", this, [this] { setFontSize(fontSpin_->value() + 1); });
    aLarger->setToolTip("Larger font (Ctrl+=)");
}

void MainWindow::buildMenu() {
    QMenu* fileMenu = menuBar()->addMenu("&File");
    QAction* aNew = fileMenu->addAction("&New...", this, &MainWindow::newFile);
    aNew->setShortcut(QKeySequence::New);
    QAction* aOpen = fileMenu->addAction("&Open...", this, &MainWindow::openFile);
    aOpen->setShortcut(QKeySequence::Open);
    fileMenu->addAction("&Close", this, &MainWindow::closeFile);
    QAction* aSave = fileMenu->addAction("&Save", this, &MainWindow::saveFile);
    aSave->setShortcut(QKeySequence::Save);
    QAction* aSaveAs = fileMenu->addAction("Save &As...", this, &MainWindow::saveFileAs);
    aSaveAs->setShortcut(QKeySequence::SaveAs);
    fileMenu->addSeparator();
    QAction* aPrint = fileMenu->addAction("&Print...", this, &MainWindow::printCurrent);
    aPrint->setShortcut(QKeySequence::Print);
    fileMenu->addSeparator();
    QAction* aExit = fileMenu->addAction("E&xit", this, &QWidget::close);
    aExit->setShortcut(QKeySequence::Quit);

    QMenu* editMenu = menuBar()->addMenu("&Edit");
    QAction* aUndo = editMenu->addAction("&Undo", input_, &QPlainTextEdit::undo);
    aUndo->setShortcut(QKeySequence::Undo);
    QAction* aRedo = editMenu->addAction("&Redo", input_, &QPlainTextEdit::redo);
    aRedo->setShortcut(QKeySequence::Redo);
    editMenu->addSeparator();
    QAction* aCut = editMenu->addAction("Cu&t", input_, &QPlainTextEdit::cut);
    aCut->setShortcut(QKeySequence::Cut);
    QAction* aCopy = editMenu->addAction("&Copy", input_, &QPlainTextEdit::copy);
    aCopy->setShortcut(QKeySequence::Copy);
    QAction* aPaste = editMenu->addAction("&Paste", input_, &QPlainTextEdit::paste);
    aPaste->setShortcut(QKeySequence::Paste);
    editMenu->addSeparator();
    QAction* aSelAll = editMenu->addAction("Select &All", input_, &QPlainTextEdit::selectAll);
    aSelAll->setShortcut(QKeySequence::SelectAll);

    QMenu* viewMenu = menuBar()->addMenu("&View");
    QAction* aZoomIn = viewMenu->addAction("Zoom &In", this, [this] { setFontSize(fontSpin_->value() + 1); });
    aZoomIn->setShortcuts({QKeySequence::ZoomIn, QKeySequence("Ctrl+=")});
    QAction* aZoomOut = viewMenu->addAction("Zoom &Out", this, [this] { setFontSize(fontSpin_->value() - 1); });
    aZoomOut->setShortcut(QKeySequence::ZoomOut);
    QAction* aZoomReset = viewMenu->addAction("&Reset Zoom", this, [this] { setFontSize(10); });
    aZoomReset->setShortcut(QKeySequence("Ctrl+0"));
    viewMenu->addSeparator();
    viewMenu->addAction("&Input", this, [this] { tabs_->setCurrentIndex(0); })->setShortcut(QKeySequence("Ctrl+1"));
    viewMenu->addAction("O&utput", this, [this] { tabs_->setCurrentWidget(output_); })->setShortcut(QKeySequence("Ctrl+2"));
    viewMenu->addAction("&Console", this, [this] { tabs_->setCurrentWidget(console_); })->setShortcut(QKeySequence("Ctrl+3"));
    viewMenu->addAction("O&ptions", this, [this] { tabs_->setCurrentIndex(3); })->setShortcut(QKeySequence("Ctrl+4"));

    // Run / Stop, as jNormaliz's Normaliz menu (also on the toolbar).
    QMenu* nmzMenu = menuBar()->addMenu("&Normaliz");
    runAct_ = nmzMenu->addAction("&Run", this, &MainWindow::startCompute);
    runAct_->setShortcuts({QKeySequence("F5"), QKeySequence("Ctrl+R")});
    runAct_->setToolTip("Run Normaliz on the current input (F5)");
    stopAct_ = nmzMenu->addAction("&Stop", this, &MainWindow::stopCompute);
    stopAct_->setShortcut(QKeySequence("Shift+F5"));
    stopAct_->setToolTip("Interrupt the computation (Shift+F5)");
    stopAct_->setEnabled(false);

    QMenu* helpMenu = menuBar()->addMenu("&Help");
    helpMenu->addAction("&Help", this, [this] {
        QMessageBox::information(this, "Normaliz GUI - Help",
            "<b>How to use</b><br>"
            "1. Enter a Normaliz input in the Input tab (or File &gt; Open).<br>"
            "2. Tick computation goals beside the editor, or none for Normaliz's default goals.<br>"
            "3. Run (F5); Stop (Shift+F5) cancels. The Console tab shows the engine log live; "
            "the Output tab shows the result.<br><br>"
            "Any of libnormaliz's ~150 computation goals (ConeProperty) can also be "
            "requested by typing its name on a line in the input editor, exactly as "
            "on the normaliz command line - the checkboxes are just a convenience "
            "subset.<br><br>"
            "The toolbar sets the algorithm and the precision; the Options tab holds the "
            "algorithmic variants, Ignore, output files, threads and font size. Every "
            "option is the matching normaliz command-line flag.<br><br>"
            "Font size: View &gt; Zoom In / Zoom Out (Ctrl+= / Ctrl+-, Ctrl+0 resets) or "
            "Ctrl+mouse wheel. Tabs: Ctrl+1 .. Ctrl+4.<br><br>"
            "Full documentation is in the gui/doc folder.");
    });
    helpMenu->addSeparator();
    helpMenu->addAction("Normaliz &website", this, [] {
        QDesktopServices::openUrl(QUrl("https://github.com/Normaliz/Normaliz"));
    });
    helpMenu->addAction("Normaliz &manual", this, [] {
        QDesktopServices::openUrl(QUrl("https://github.com/Normaliz/Normaliz/blob/master/doc/Normaliz.pdf"));
    });
    helpMenu->addAction("Mathematical &background", this, [this] {
        QMessageBox::information(this, "Mathematical background",
            "<b>Normaliz</b> computes Hilbert bases of rational cones and the "
            "normalization of affine monoids, Hilbert/Ehrhart series, volumes and "
            "lattice points.<br><br>"
            "Key algorithm: pyramid decomposition (Bruns, Ichim, Soeger).<br><br>"
            "Papers and documentation: "
            "<a href='https://github.com/Normaliz/Normaliz'>github.com/Normaliz/Normaliz</a>.");
    });
    helpMenu->addSeparator();
    helpMenu->addAction("&About", this, [this] {
        QMessageBox::about(this, "About Normaliz GUI",
            "<b>Normaliz GUI</b> version " NMZ_GUI_VERSION "<br>"
            "A desktop interface for Normaliz, built on libnormaliz.<br><br>"
            "Normaliz by W. Bruns, B. Ichim, Ch. Soeger, U. v. d. Ohe.<br>"
            "GPL v3.");
    });
}

// The normaliz command-line flags for the current controls (no program name,
// no project). Everything the user can set maps to exactly one CLI flag, so the
// worker can hand them to libnormaliz's own OptionsHandler.
std::vector<std::string> MainWindow::currentFlags() const {
    std::vector<std::string> f;
    const std::vector<GoalDef>& goals = goalTable();
    for (size_t i = 0; i < cbGoals_.size(); ++i)
        if (cbGoals_[i]->isChecked()) f.push_back("--" + toString(goals[i].prop));
    const AlgoDef& a = algoTable()[algoCombo_->currentIndex()];
    if (*a.prop) f.push_back(std::string("--") + a.prop);
    if (precCombo_->currentIndex() == 1) f.push_back("--BigInt");
    const std::vector<VariantDef>& vars = variantTable();
    for (size_t i = 0; i < variantBoxes_.size(); ++i) {
        if (variantBoxes_[i]->currentIndex() == 1) f.push_back(std::string("--") + vars[i].force);
        if (variantBoxes_[i]->currentIndex() == 2) f.push_back(std::string("--") + vars[i].block);
    }
    const std::vector<FlagDef>& flags = flagTable();
    for (size_t i = 0; i < cbFlags_.size(); ++i)
        if (cbFlags_[i]->isChecked()) f.push_back(std::string("--") + flags[i].prop);
    if (ignoreCb_->isChecked()) f.push_back("-i");
    if (filesCombo_->currentIndex() == 1) f.push_back("-f");
    if (filesCombo_->currentIndex() == 2) f.push_back("-a");
    return f;
}

void MainWindow::setFontSize(int pt) {
    pt = std::max(fontSpin_->minimum(), std::min(fontSpin_->maximum(), pt));
    for (QPlainTextEdit* w : {input_, output_, console_}) {
        QFont f = w->font();
        f.setPointSize(pt);
        w->setFont(f);
    }
    if (fontSpin_->value() != pt) {
        QSignalBlocker block(fontSpin_);
        fontSpin_->setValue(pt);
    }
    QSettings("Normaliz", "Normaliz GUI").setValue("fontSize", pt);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::Wheel) {
        auto* we = static_cast<QWheelEvent*>(event);
        if (we->modifiers() & Qt::ControlModifier) {
            const int dy = we->angleDelta().y();
            if (dy != 0) setFontSize(fontSpin_->value() + (dy > 0 ? 1 : -1));
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

// Move what the worker logged since the last tick into the Console tab, keeping
// the view at the end unless the user scrolled up to read.
void MainWindow::drainConsole() {
    std::string chunk;
    {
        std::lock_guard<std::mutex> g(live_->m);
        chunk.swap(live_->pending);
    }
    if (chunk.empty()) return;
    QScrollBar* sb = console_->verticalScrollBar();
    const bool atEnd = sb->value() == sb->maximum();
    QTextCursor c(console_->document());
    c.movePosition(QTextCursor::End);
    c.insertText(QString::fromLocal8Bit(chunk.data(), static_cast<int>(chunk.size())));
    if (atEnd) sb->setValue(sb->maximum());
}

void MainWindow::updateTitle() {
    QString name = currentPath_.isEmpty() ? "untitled.in" : QFileInfo(currentPath_).fileName();
    setWindowTitle(QString("Normaliz - %1[*]").arg(name));
    setWindowModified(input_->document()->isModified());
}

// Prompt to save when there are unsaved edits. Returns false if the caller
// should abort (user chose Cancel, or a requested save did not complete).
bool MainWindow::maybeSave() {
    if (!input_->document()->isModified())
        return true;
    QMessageBox::StandardButton ret = QMessageBox::warning(
        this, "Normaliz",
        "The input has unsaved changes.\nDo you want to save them?",
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (ret == QMessageBox::Save) {
        saveFile();
        return !input_->document()->isModified();  // false if Save As was cancelled
    }
    return ret != QMessageBox::Cancel;  // Discard -> true, Cancel -> false
}

void MainWindow::closeEvent(QCloseEvent* event) {
    // Do not tear the process down under a running worker: stop the engine and
    // wait for it (jNormaliz offered the same interrupt-on-exit).
    if (watcher_.isRunning()) {
        QMessageBox::StandardButton ret = QMessageBox::question(
            this, "Normaliz", "A computation is running.\nStop it and exit?",
            QMessageBox::Yes | QMessageBox::No);
        if (ret != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        nmz_interrupted = 1;
        watcher_.waitForFinished();
    }
    if (maybeSave())
        event->accept();
    else
        event->ignore();
}

// New: ask for a matrix size and load a zero-filled cone template to edit,
// mirroring jNormaliz's "New input" dialog.
// Changing the input while the worker holds a copy and is about to fill the
// output pane is a confusing workflow (jNormaliz disabled it too); refuse until
// the run finishes or is stopped.
bool MainWindow::busyGuard() {
    if (watcher_.isRunning()) {
        statusBar()->showMessage("A computation is running - stop it first.");
        return true;
    }
    return false;
}

void MainWindow::newFile() {
    if (busyGuard()) return;
    if (!maybeSave()) return;
    // Caps keep the generated template at a size the editor can handle; a
    // hand-edited skeleton beyond 500 x 5000 is not a realistic workflow.
    bool ok = false;
    int cols = QInputDialog::getInt(this, "New input", "Ambient dimension (columns):",
                                    2, 1, 500, 1, &ok);
    if (!ok) return;
    int rows = QInputDialog::getInt(this, "New input", "Number of generators (rows):",
                                    2, 1, 5000, 1, &ok);
    if (!ok) return;
    QString t = QString("amb_space %1\ncone %2\n").arg(cols).arg(rows);
    for (int i = 0; i < rows; ++i) {
        QStringList z;
        for (int j = 0; j < cols; ++j) z << "0";
        t += z.join(' ') + "\n";
    }
    input_->setPlainText(t);
    currentPath_.clear();
    input_->document()->setModified(false);
    updateTitle();
}

void MainWindow::openFile() {
    if (busyGuard()) return;
    if (!maybeSave()) return;
    QString path = QFileDialog::getOpenFileName(this, "Open input", QString(),
                                                "Normaliz input (*.in);;All files (*)");
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        statusBar()->showMessage("Cannot open " + path);
        return;
    }
    input_->setPlainText(QString::fromUtf8(f.readAll()));
    currentPath_ = path;
    input_->document()->setModified(false);
    updateTitle();
    statusBar()->showMessage("Opened " + path);
}

void MainWindow::saveFile() {
    if (currentPath_.isEmpty()) { saveFileAs(); return; }
    QFile f(currentPath_);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        statusBar()->showMessage("Cannot save " + currentPath_);
        return;
    }
    f.write(input_->toPlainText().toUtf8());
    input_->document()->setModified(false);
    updateTitle();
    statusBar()->showMessage("Saved " + currentPath_);
}

void MainWindow::saveFileAs() {
    QString start = currentPath_.isEmpty() ? "untitled.in" : currentPath_;
    QString path = QFileDialog::getSaveFileName(this, "Save input", start,
                                                "Normaliz input (*.in);;All files (*)");
    if (path.isEmpty()) return;
    currentPath_ = path;
    saveFile();
}

void MainWindow::closeFile() {
    if (busyGuard()) return;
    if (!maybeSave()) return;
    input_->clear();
    output_->clear();
    console_->clear();
    currentPath_.clear();
    input_->document()->setModified(false);
    updateTitle();
    statusBar()->showMessage("Closed");
}

void MainWindow::printCurrent() {
    // jNormaliz printed the selected tab; print the visible Output/Console tab
    // when it has content, otherwise the input editor.
    QPlainTextEdit* target = input_;
    if (tabs_->currentWidget() == output_ && !output_->toPlainText().isEmpty())
        target = output_;
    else if (tabs_->currentWidget() == console_ && !console_->toPlainText().isEmpty())
        target = console_;
    QPrinter printer;
    QPrintDialog dlg(&printer, this);
    if (dlg.exec() != QDialog::Accepted) return;
    target->print(&printer);
}

// Worker thread. All exceptions are caught here; none may escape into Qt.
// Follows the CLI step by step, with libnormaliz's own pieces: the flags go
// through OptionsHandler::handle_commandline (normaliz.cpp:357), the .in text
// through readNormalizInput (normaliz.cpp:638 / 649, which honours -i), then
// activateDefaultMode (normaliz.cpp:408) and compute(getToCompute())
// (normaliz.cpp:424); the writer gets applyOutputOptions (normaliz.cpp:406).
// So the GUI accepts and computes exactly what `normaliz <flags> file` would.
MainWindow::Result MainWindow::runCompute(std::string inputText, Request req, std::shared_ptr<LiveLog> live) {
    Result r;
    LogBuf logBuf(std::move(live));
    std::ostream vlog(&logBuf);
    try {
        VerboseCapture vc(vlog);   // before any Cone exists - see VerboseCapture

        // Per-run render directory, created before the options are parsed: its
        // <dir>/result is the project name, as a file name is on the CLI.
        QTemporaryDir tmp;
        if (!tmp.isValid())
            throw std::runtime_error("cannot create a temporary directory for rendering the result");

        OptionsHandler options;
        std::vector<std::string> argv{"normaliz"};   // handle_commandline skips argv[0]
        argv.insert(argv.end(), req.flags.begin(), req.flags.end());
        // Passed WITH ".in": setProjectName cuts the name at the LAST ".in" it finds
        // (options.cpp:80-86), so a temp path that itself contains ".in" (a user
        // folder like C:/Users/j.ingram) would otherwise be truncated.
        argv.push_back(std::string((tmp.path() + "/result.in").toLocal8Bit().constData()));
        options.handle_commandline(argv);

        // Parse the .in text with Normaliz's own parser (same path as the CLI).
        // The mpq parse handles every rational input type; if the input declares a
        // number_field it throws NumberFieldInputException and we re-parse on the
        // algebraic (renf_elem_class) path, exactly as normaliz.cpp dispatches.
        std::map<NumParam::Param, long> num_param_input;
        std::map<BoolParam::Param, bool> bool_param_input;   // Normaliz 3.11 BoolOptions
        std::map<PolyParam::Param, std::vector<std::string> > poly_param_input;
        renf_class_ptr number_field = nullptr;
        bool algebraic = false;
        InputMap<mpq_class> input;
        InputMap<renf_elem_class> renf_input;
        try {
            std::istringstream in(inputText);
            input = readNormalizInput<mpq_class>(in, options, num_param_input, bool_param_input, poly_param_input, number_field);
        } catch (const NumberFieldInputException&) {
            std::istringstream in(inputText);
            renf_input = readNormalizInput<renf_elem_class>(in, options, num_param_input, bool_param_input, poly_param_input, number_field);
            algebraic = true;
        }

        // A Stop pressed during parsing must hold: Cone::compute clears
        // nmz_interrupted on entry, so it has to be honored here.
        if (nmz_interrupted)
            throw InterruptException("stopped before the computation started");

        applyThreadLimit(req.threads);

        // No goal from the controls or the file -> the engine's default goals.
        options.activateDefaultMode();
        const ConeProperties requested = options.getToCompute();

        std::ostringstream oss;
        std::string notComputable;

        if (algebraic) {
            InputMap<renf_elem_class> add_input = extractAdditionalInput(renf_input);
            Cone<renf_elem_class> cone(renf_input);
            cone.setRenf(number_field);
            // Polynomial / numerical / boolean parameters and the project name
            // apply on the algebraic path too (the CLI sets them for both cone
            // types in compute_and_output, normaliz.cpp:445-450).
            cone.setPolyParams(poly_param_input);
            cone.setNumericalParams(num_param_input);
            cone.setBoolParams(bool_param_input);
            cone.setProjectName(options.getProjectName());
            // Options pass unchanged; of the goals, only the engine-permitted
            // (geometric) ones apply on renf. DefaultMode is narrowed by the
            // engine itself (cone.cpp:4861-4862).
            ConeProperties props = requested.options();
            const ConeProperties goals = requested.goals();
            int skipped = 0;
            for (size_t i = 0; i < ConeProperty::EnumSize; ++i) {
                ConeProperty::Enum e = static_cast<ConeProperty::Enum>(i);
                if (!goals.test(e)) continue;
                if (renfApplicable(e)) props.set(e); else ++skipped;
            }
            const bool bigIntIgnored = props.test(ConeProperty::BigInt);
            props.reset(ConeProperty::BigInt);
            try {
                cone.compute(props);
                if (!add_input.empty()) {   // apply add_* input as the CLI does
                    cone.modifyCone(add_input);
                    ConeProperties after;
                    after.set(ConeProperty::SupportHyperplanes);
                    cone.compute(after);
                }
            } catch (const NotComputableException& e) {
                notComputable = e.what();   // still render what was computed
            }
            // A Stop arriving after compute finished must not poison the
            // rendering (Output may run extra computations); the CLI resets
            // the flag before write_files for the same reason.
            nmz_interrupted = 0;
            if (!notComputable.empty())
                oss << "Not all requested goals could be computed:\n" << notComputable
                    << "\nShowing the available results.\n\n";
            oss << renderFullOutput(cone, number_field, options, tmp.path());
            if (skipped > 0)
                oss << "\n(" << skipped << " requested goal(s) not applicable to "
                       "algebraic input were skipped.)\n";
            if (bigIntIgnored)
                oss << "\n(BigInt is not applicable to algebraic input; ignored.)\n";
        } else {
            InputMap<mpq_class> add_input = extractAdditionalInput(input);
            Cone<mpz_class> cone(input);
            // An integrand polynomial / numerical / boolean parameters, if the input
            // declared them (needed for Integral, weighted Ehrhart via CoCoALib),
            // and the project name, as normaliz.cpp:445-450.
            cone.setPolyParams(poly_param_input);
            cone.setNumericalParams(num_param_input);
            cone.setBoolParams(bool_param_input);
            cone.setProjectName(options.getProjectName());
            try {
                cone.compute(requested);
                if (!add_input.empty()) {   // apply add_* input as the CLI does
                    cone.modifyCone(add_input);
                    ConeProperties after;
                    after.set(ConeProperty::SupportHyperplanes);
                    cone.compute(after);
                }
            } catch (const NotComputableException& e) {
                notComputable = e.what();   // still render what was computed
            }
            nmz_interrupted = 0;   // see the comment on the algebraic branch
            if (!notComputable.empty())
                oss << "Not all requested goals could be computed:\n" << notComputable
                    << "\nShowing the available results.\n\n";
            oss << renderFullOutput(cone, nullptr, options, tmp.path());
            if (options.isUseLongLong())
                oss << "\n(LongLong from the input is ignored: the GUI always "
                       "computes with arbitrary precision.)\n";
        }

        r.ok = true;
        r.text = oss.str();
    } catch (const InterruptException&) {
        r.stopped = true;
        r.text = "Computation stopped.";
    } catch (const std::exception& e) {
        r.text = std::string("Error: ") + e.what();
    } catch (...) {
        r.text = "Error: unknown exception in libnormaliz";
    }
    r.console = logBuf.all();
    return r;
}

// Headless entry point for the hidden `--run <in> <out> [flags]` flag. Runs the
// same worker as the Run action with the given flags (goals also come from the
// .in text, like the CLI) and returns the rendered Output text.
std::string MainWindow::runHeadless(const std::string& inputText, const std::vector<std::string>& flags,
                                    std::string* console) {
    Request req;
    req.flags = flags;
    nmz_interrupted = 0;
    Result r = runCompute(inputText, req, nullptr);
    if (console) *console = r.console;
    return r.text;
}

// The pairs among `flags` that the engine refuses together. The engine has one
// message for every pair (cone_property.cpp:1002), so each pair is put to the
// same check on its own; the rule stays the engine's, no table is kept here.
std::vector<std::pair<std::string, std::string>> MainWindow::conflictingFlags(const std::vector<std::string>& flags) {
    std::vector<std::pair<std::string, std::string>> pairs;
    for (size_t i = 0; i < flags.size(); ++i) {
        for (size_t j = i + 1; j < flags.size(); ++j) {
            OptionsHandler probe;
            try {
                probe.handle_commandline({"normaliz", flags[i], flags[j]});
            } catch (const std::exception&) {
                continue;   // not a flag the handler knows: no pair to name
            }
            try {
                ConeProperties cps = probe.getToCompute();
                cps.check_conflicting_variants();
            } catch (const BadInputException&) {
                pairs.emplace_back(flags[i], flags[j]);
            }
        }
    }
    return pairs;
}

void MainWindow::startCompute() {
    if (watcher_.isRunning()) return;
    Request req;
    req.flags = currentFlags();
    req.threads = threadsSpin_->value();

    // Contradictory choices are refused before the run, by the same engine check
    // compute() applies (ConeProperties::check_conflicting_variants,
    // cone_property.cpp:954), with the engine's own message.
    try {
        OptionsHandler probe;
        std::vector<std::string> argv{"normaliz"};
        argv.insert(argv.end(), req.flags.begin(), req.flags.end());
        probe.handle_commandline(argv);
        ConeProperties cps = probe.getToCompute();
        cps.check_conflicting_variants();
    } catch (const std::exception& e) {
        // The engine's message names no option, so name the pairs it refuses.
        QString text = "These options cannot be combined:\n";
        for (const auto& p : conflictingFlags(req.flags))
            text += QString("\n  %1\n  %2\n").arg(describeFlag(p.first), describeFlag(p.second));
        text += QString("\nNormaliz: %1").arg(e.what());
        QMessageBox::warning(this, "Normaliz", text);
        return;
    }

    // Capture the editor text on the GUI thread; the worker must not touch widgets.
    std::string inputText = input_->toPlainText().toStdString();

    // Console header per run, as jNormaliz showed: time, file and the equivalent
    // command line (also a record to reproduce the run with the CLI).
    const QString file = currentPath_.isEmpty() ? QString("untitled.in") : currentPath_;
    QString cmd = "normaliz";
    for (const std::string& f : req.flags) cmd += " " + QString::fromStdString(f);
    if (req.threads > 0) cmd += QString(" -x=%1").arg(req.threads);
    cmd += " " + QFileInfo(file).completeBaseName();
    console_->setPlainText(QString("[%1] %2\nCommand line: %3\n\n")
                               .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"), file, cmd));
    {
        std::lock_guard<std::mutex> g(live_->m);
        live_->pending.clear();
    }

    nmz_interrupted = 0;   // clear any stale interrupt request from a previous Stop
    runAct_->setEnabled(false);
    stopAct_->setEnabled(true);
    runningLabel_->setVisible(true);
    statusBar()->showMessage("Computing...");
    output_->setPlainText("");
    tabs_->setCurrentWidget(console_);   // follow the run live
    elapsedLabel_->setText("Elapsed: 0.0s");
    elapsed_.start();
    tick_->start();
    watcher_.setFuture(QtConcurrent::run(&MainWindow::runCompute, inputText, req, live_));
}

void MainWindow::stopCompute() {
    // Request interruption. libnormaliz checks nmz_interrupted inside its loops
    // and throws InterruptException, which the worker catches.
    nmz_interrupted = 1;
    stopAct_->setEnabled(false);
    statusBar()->showMessage("Stopping...");
}

// Demo/screenshot hook (hidden `--demo <in> <png>` in main.cpp): load the
// input, run the real compute path, and when it finishes switch to the Output
// tab, save a screenshot and quit. Reuses startCompute/computeFinished so the
// screenshot shows a genuine result, not a mock-up.
void MainWindow::demoShot(const QString& inputText, const QString& pngPath) {
    input_->setPlainText(inputText);
    input_->document()->setModified(false);
    updateTitle();
    connect(&watcher_, &QFutureWatcher<Result>::finished, this, [this, pngPath]() {
        tabs_->setCurrentWidget(output_);   // computeFinished already filled it
        QTimer::singleShot(200, this, [this, pngPath]() {
            grab().save(pngPath);
            QApplication::quit();
        });
    });
    QTimer::singleShot(300, this, &MainWindow::startCompute);
}

void MainWindow::showTab(int index) {
    if (index >= 0 && index < tabs_->count()) tabs_->setCurrentIndex(index);
}

void MainWindow::computeFinished() {
    tick_->stop();
    drainConsole();   // the last lines the worker logged
    const double secs = elapsed_.elapsed() / 1000.0;
    elapsedLabel_->setText(QString("Elapsed: %1s").arg(secs, 0, 'f', 1));
    const Result r = watcher_.result();
    // Guard against a pathologically large result freezing the UI: setPlainText
    // on hundreds of MB blocks the event loop. Show a bounded head with a note
    // (normal outputs are a few KB, so this never triggers in practice).
    const size_t kMaxDisplay = 4 * 1024 * 1024;
    if (r.text.size() > kMaxDisplay) {
        QString msg = QString::fromStdString(r.text.substr(0, kMaxDisplay)) +
            QString("\n\n[... output truncated for display: %1 of %2 characters shown; "
                    "the full result is too large to render without freezing the window. "
                    "Request fewer goals or run a specific property.]")
                .arg(kMaxDisplay).arg(r.text.size());
        output_->setPlainText(msg);
    } else {
        output_->setPlainText(QString::fromStdString(r.text));
    }
    const QString status = r.ok ? "finished" : (r.stopped ? "stopped" : "failed");
    console_->appendPlainText(QString("\n[%1] %2 after %3 s")
                                  .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"), status)
                                  .arg(secs, 0, 'f', 1));
    statusBar()->showMessage(r.ok ? "Ready" : (r.stopped ? "Stopped" : "Error"));
    runAct_->setEnabled(true);
    stopAct_->setEnabled(false);
    runningLabel_->setVisible(false);
    if (!r.stopped)
        tabs_->setCurrentWidget(output_);   // the result (or the error) is in Output
}
