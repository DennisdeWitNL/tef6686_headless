#include "MainWindow.h"

#include <QAbstractItemView>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QEventLoop>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSerialPortInfo>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QStatusBar>
#include <cmath>

#include "Display.h"
#include "Language.h"
#include "MpxPlot.h"
#include "Panel.h"
#include "ScanPlot.h"
#include "Screen.h"

// kHz per filter; het nummer in de lijst is de keuze (BWset) van de firmware, ook op AM
static const int BANDWIDTHS[] = {0, 56, 64, 72, 84, 97, 114, 133, 151, 168, 184, 200, 217, 236, 254, 287, 311, 48, 42, 36, 32, 28};
struct Filter { int choice; const char *khz; };
static const QList<Filter> AM_FILTERS = {{5, "1,8"}, {6, "2"}, {7, "2,4"}, {1, "3"}, {8, "3,5"}, {2, "4"}, {9, "4,7"}, {10, "5,1"}, {3, "6"}, {11, "7"}, {4, "8"}, {12, "10"}, {13, "12"}, {14, "17"}};
static const QList<Filter> WIDE_FILTERS = {{1, "3"}, {2, "4"}, {3, "6"}, {4, "8"}};            // SAM en NFM
static const QList<Filter> SSB_FILTERS = {{1, "1,5"}, {2, "2,1"}, {3, "2,7"}, {4, "4"}};
static const QList<Filter> CW_FILTERS = {{1, "0,2"}, {2, "1,5"}, {3, "2,1"}, {4, "2,7"}};      // Ook RTTY en PSK31

// De getallen in de lijsten en teksten hebben een komma; in het Engels hoort daar een punt
static QString decimal(QString number) { return number.replace(',', QLocale().decimalPoint()); }

MainWindow::MainWindow() {
    display = new Display(tuner);
    display->setMessage(tr("Geen verbinding"));
    screen = new Screen;
    screen->hide();
    plot = new ScanPlot(tuner);
    mpxPlot = new MpxPlot(tuner);
    mpxPlot->hide();
    log = new QPlainTextEdit;
    log->setReadOnly(true);
    log->setMaximumBlockCount(300);
    log->setFixedHeight(130);

    source = new PanelChoice;
    source->setMinimumContentsLength(24);
    source->setAccessibleName(tr("Tuner"));
    toggle = new PanelKey(tr("Verbinden"));
    bar = new QWidget;
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(source, 1);
    row->addWidget(toggle);

    auto *central = new QWidget;
    auto *layout = new QVBoxLayout(central);
    layout->addWidget(bar);
    layout->addWidget(display, 1);
    layout->addWidget(screen, 1);
    layout->addWidget(buildKeys());
    layout->addWidget(buildControls());
    layout->addWidget(mpxPlot);
    layout->addWidget(plot);
    layout->addWidget(log);
    setCentralWidget(central);
    statusText = new QLabel(tr("Kies een tuner en klik op Verbinden"));
    statusBar()->addWidget(statusText, 1);
    buildMenus();

    connect(toggle, &QPushButton::clicked, this, &MainWindow::toggleConnection);
    connect(display, &Display::wheelStep, this, &MainWindow::step);
    connect(plot, &ScanPlot::tune, this, &MainWindow::tune);
    connect(&link, &Link::line, this, [this](const QByteArray &line) {
        if (line.startsWith('#') || line == "k" || line == "e" || line == "sb" || line == "sk" || line == "s1" || line == "s0") return screenLine(line);
        if (log->isVisible() && !line.isEmpty()) log->appendPlainText(QString::fromLatin1(line.left(200)));
        tuner.receive(line);
    });
    connect(&link, &Link::ready, this, [this] {
        // De ESP32 start soms opnieuw als de poort opengaat: blijf vragen tot de firmware antwoordt
        link.send("x");
        knock.start(1000);
        status(tr("%1: wachten op antwoord van de tuner…").arg(targetLabel));
    });
    connect(&link, &Link::closed, this, &MainWindow::finish);
    connect(&knock, &QTimer::timeout, this, [this] { link.send("x"); });
    connect(&tuner, &Tuner::connected, this, [this] {
        knock.stop();
        link.send("d1");                                     // Ook de gegevens voor het display
        crystalAsked = 0;
        crystalWait.start(1000);
        link.send("Y" + QByteArray::number(volume->value()));
        status(tr("%1: verbonden").arg(targetLabel));
        askScreen();
    });
    connect(&link, &Link::received, &silence, qOverload<>(&QTimer::start));
    screenWait.setSingleShot(true);
    connect(&screenWait, &QTimer::timeout, this, [this] {
        if (stage == TrySpeed) {                             // De USB-chip kan het niet aan: de tuner gaat na 2 s zelf terug
            link.setSpeed(115200);
            stage = AskSpeed;
            screenWait.start(2500);
        } else if (stage == AskSpeed && screen->property("slow").toBool()) {
            stage = AskScreen;
            link.send("s1");
            screenWait.start(4000);
        } else if (stage != Mirroring && mirrored) {         // De knoppen en het beeld blijven staan
            if (++missed > 2) return restart();
            stage = AskScreen;
            link.send("s1");
            screenWait.start(4000);
        } else if (stage != Mirroring) {
            stage = Idle;
            showScreen(false);
            status(tr("%1: verbonden. Voor het echte scherm is de nieuwste headless-firmware nodig").arg(targetLabel));
        }
    });
    alive.setInterval(500);                                  // Teken van leven, en de toetsen nog eens
    connect(&alive, &QTimer::timeout, this, [this] { link.send("k" + QByteArray::number(screen->held())); });
    silence.setSingleShot(true);
    silence.setInterval(10000);
    connect(&silence, &QTimer::timeout, this, [this] {       // De tuner is opnieuw gestart, of de computer heeft geslapen
        if (mirrored) restart();
    });
    connect(screen, &Screen::keysChanged, this, [this](int keys) { link.send("k" + QByteArray::number(keys)); });
    connect(screen, &Screen::turned, this, [this](int clicks) { link.send("r" + QByteArray::number(clicks)); });
    connect(screen, &Screen::touched, this, [this](int x, int y) { link.send("q" + QByteArray::number(x) + "," + QByteArray::number(y)); });
    connect(screen, &Screen::released, this, [this] { link.send("q"); });
    connect(&tuner, &Tuner::problem, this, [this](const QString &text) { status(targetLabel + ": " + text); });
    connect(&tuner, &Tuner::changed, this, &MainWindow::updateControls);
    // Vraag het kristal pas als de snelheid van de USB-poort vaststaat, anders gaat het antwoord verloren bij het omschakelen.
    // En nog eens als er niets komt: in een menu slaat de tuner deze vraag over
    connect(&crystalWait, &QTimer::timeout, this, [this] {
        if (!tuner.on || tuner.crystal.khz || crystalAsked >= 10) return crystalWait.stop();
        if (stage == AskSpeed || stage == TrySpeed) return;
        crystalAsked++;
        link.send("i");
    });
    connect(&tuner, &Tuner::crystalKnown, this, [this] {
        crystalWait.stop();
        if (tuner.crystal.open) status(tr("%1: verbonden. D15 is niet aangesloten: zie Tuner → Kristal en D15").arg(targetLabel));
    });
    connect(&tuner, &Tuner::scanned, this, [this] {
        scanButton->setEnabled(true);
        showPlot->setChecked(true);
        plot->update();
        status(tr("%1 punten gemeten. Klik in de grafiek om af te stemmen.").arg(tuner.scan.size()));
    });

    connect(&tuner, &Tuner::mpxMeasured, this, [this] {
        mpxWait.stop();
        mpxPlot->measured();
    });
    connect(&tuner, &Tuner::mpxAnswered, this, [this](bool possible) {
        mpxWait.stop();
        if (possible) return;
        tuner.mpx = {};
        mpxPlot->setMessage(tr("De tuner kan het MPX-signaal nu niet meten"));
    });
    mpxWait.setSingleShot(true);
    mpxWait.setInterval(3000);
    connect(&mpxWait, &QTimer::timeout, this, [this] {
        mpxPlot->setMessage(tr("Geen antwoord. Zet eerst de nieuwste headless-firmware op de tuner"));
    });

    connect(&frame, &QTimer::timeout, display, qOverload<>(&QWidget::update));
    frame.start(33);
    connect(&ports, &QTimer::timeout, this, &MainWindow::refreshPorts);
    ports.start(2000);
    refreshPorts();
    updateControls();

    QSettings settings;
    resize(settings.value("size", QSize(680, 760)).toSize());
    showPlot->setChecked(settings.value("plot", false).toBool());
    plot->setVisible(showPlot->isChecked());
    log->hide();
}

// De knoppen die op een tuner met scherm zitten. Ingedrukt houden werkt; de combinaties hebben een eigen toets
QWidget *MainWindow::buildKeys() {
    keyRow = new QWidget;
    auto *row = new QHBoxLayout(keyRow);
    row->setContentsMargins(0, 2, 0, 2);
    row->setSpacing(6);
    auto *grid = new QGridLayout;
    grid->setSpacing(6);
    row->addLayout(grid, 1);
    const auto key = [this, grid](int column, const QString &text, const QString &legend, int code, const QString &tip) {
        auto *b = new PanelKey(text, legend);
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolTip(tip + tr("\nTwee tegelijk: rechtsklik (of Shift-klik) op de ene en klik op de andere"));
        b->setObjectName(text);
        keyButtons[code] = b;
        // Vastzetten is nog niet indrukken: anders telt de eerste knop als lang ingedrukt voordat de tweede erbij is
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(b, &QPushButton::customContextMenuRequested, this, [this, code] {
            const int first = armed;
            arm(first ? 0 : code);
            if (first && first != code) combine(first, code);    // De tweede knop mag ook met rechts
        });
        connect(b, &QPushButton::pressed, this, [this, code] {
            if (!armed && QApplication::keyboardModifiers().testFlag(Qt::ShiftModifier)) return arm(code);
            const int first = armed;
            arm(0);
            if (!first) screen->hold(code, true);
            else if (first != code) combine(first, code);
        });
        connect(b, &QPushButton::released, this, [this, code] { if (!combining) screen->hold(code, false); });
        grid->addWidget(b, 0, column);
    };
    key(0, "BAND", tr("lang: RDS"), Screen::Band, tr("Band. Lang: uitgebreide RDS, op AM scherm uit (toets B)"));
    key(1, "MODE", tr("lang: menu"), Screen::Mode, tr("Afstemwijze. Lang: menu (toets M)"));
    key(2, "BW", tr("lang: stereo"), Screen::Bandwidth, tr("Bandbreedte. Lang: stereo of mono op FM (toets W)"));
    const auto pair = [this, grid](int column, const QString &text, const QString &legend, int first, int second, const QString &tip) {
        auto *b = new PanelKey(text, legend);
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolTip(tip);
        b->setObjectName(legend);
        keyButtons[first | second] = b;
        connect(b, &QPushButton::clicked, this, [this, first, second] { arm(0); combine(first, second); });
        grid->addWidget(b, 1, column);
    };
    pair(0, tr("MPX"), "BW + BAND", Screen::Bandwidth, Screen::Band, tr("MPX-spectrum op FM, de banden op korte golf. Vanaf het hoofdscherm; MODE sluit het"));
    pair(1, tr("SPECTRUM"), "BW + MODE", Screen::Bandwidth, Screen::Mode, tr("Spectrum van de band. Vanaf het hoofdscherm; MODE sluit het"));
    pair(2, tr("SLOT"), "BAND + MODE", Screen::Band, Screen::Mode, tr("Toetsen op slot, en weer los"));
    knob = new PanelKnob;
    connect(knob, &PanelKnob::turned, screen, &Screen::turned);
    connect(screen, &Screen::turned, knob, &PanelKnob::show);
    connect(knob, &PanelKnob::pushed, this, [this](bool down) { screen->hold(Screen::Knob, down); });
    connect(screen, &Screen::keysChanged, this, [this](int keys) {
        if (keys) light(); else QTimer::singleShot(250, this, &MainWindow::light);                // Ook een korte druk is te zien
    });
    row->addSpacing(10);
    row->addWidget(knob);
    row->addSpacing(4);
    keyRow->hide();
    return keyRow;
}

void MainWindow::light() {
    const int down = screen->held() | armed | combining;
    for (auto it = keyButtons.cbegin(); it != keyButtons.cend(); ++it) it.value()->setLit((down & it.key()) == it.key());
    knob->setLit(down & Screen::Knob);
}

void MainWindow::arm(int key) {
    if (key == armed) return;
    armed = key;
    light();
    if (key) status(tr("%1 staat vast: klik nu op de knop die tegelijk ingedrukt moet worden").arg(keyButtons[key]->text()));
    else status(tr("%1: verbonden").arg(targetLabel));
}

void MainWindow::combine(int first, int second) {
    if (combining) return;
    // De firmware kent BW + ... en BAND + MODE in deze volgorde
    if (second == Screen::Bandwidth || (second == Screen::Band && first == Screen::Mode)) std::swap(first, second);
    combining = first | second;
    light();
    status(tr("%1 + %2 ingedrukt").arg(keyButtons[first]->text(), keyButtons[second]->text()));
    screen->hold(first, true);
    QTimer::singleShot(200, this, [this, second] { screen->hold(second, true); });
    const int hold = first == Screen::Band ? 2100 : 700;     // Het slot wil 1,5 s
    QTimer::singleShot(hold, this, [this, first, second] {
        combining = 0;
        screen->hold(second, false);
        screen->hold(first, false);
        light();
    });
}

void MainWindow::askScreen() {
    screen->setProperty("slow", false);
    if (!mirror->isChecked()) return;
    if (link.isSerial()) {
        stage = AskSpeed;
        link.send("sb");
        screenWait.start(2000);
    } else {
        stage = AskScreen;
        link.send("s1");
        screenWait.start(4000);
    }
}

void MainWindow::screenLine(const QByteArray &line) {
    if (line.startsWith('#')) {
        if (stage == Mirroring && !screen->receive(line)) {  // Een beschadigde regel: vraag het hele scherm opnieuw
            log->appendPlainText(tr("Beschadigde regel van het scherm (nr. %1): alles opnieuw gevraagd").arg(++damaged));
            stage = AskScreen;
            link.send("s1");
            screenWait.start(4000);
        }
    } else if (line == "e") {
        if (stage == Mirroring) screen->finished();
    } else if (line == "sb" && stage == AskSpeed) {
        stage = TrySpeed;
        screen->setProperty("slow", true);
        link.setSpeed(921600);
        QTimer::singleShot(100, this, [this] { if (stage == TrySpeed) link.send("k0"); });
        screenWait.start(1000);
    } else if (line == "sk" && stage == TrySpeed) {
        stage = AskScreen;
        link.send("s1");
        screenWait.start(4000);
    } else if (line == "s1" && stage == AskScreen) {
        screenWait.stop();
        stage = Mirroring;
        mirrored = true;
        missed = 0;
        screen->clear();
        showScreen(true);
    }
}

void MainWindow::restart() {
    showScreen(false);
    screenWait.stop();
    stage = Idle;
    missed = 0;
    link.setSpeed(115200);
    tuner.reset();
    display->setMessage(tr("Verbinden..."));
    status(tr("%1: wachten op antwoord van de tuner…").arg(targetLabel));
    link.send("x");
    knock.start(1000);
}

void MainWindow::showScreen(bool on) {
    if (!on) arm(0);
    if (on) alive.start(); else alive.stop();
    display->setVisible(!on);
    screen->setVisible(on);
    keyRow->setVisible(on && !compact->isChecked());
    if (on) screen->setFocus();
}

QWidget *MainWindow::buildControls() {
    controls = new QWidget;
    auto *rows = new QVBoxLayout(controls);
    rows->setContentsMargins(0, 0, 0, 0);
    const auto button = [this](const QString &text, auto action) {
        auto *b = new PanelKey(text);
        connect(b, &QPushButton::clicked, this, action);
        return b;
    };

    stepBox = new PanelChoice;
    stepBox->addItems({tr("Stap: automatisch"), tr("10 / 1 kHz"), tr("100 / 10 kHz"), tr("1 MHz / 100 kHz"), tr("10 / 1 MHz")});
    stepBox->setToolTip(tr("Stapgrootte op FM / op AM"));
    stepBox->setAccessibleName(tr("Stapgrootte"));
    connect(stepBox, &QComboBox::currentIndexChanged, this, [this](int i) { display->setStep(i); });
    frequency = new QLineEdit;
    frequency->setPlaceholderText(decimal("98,0"));
    frequency->setToolTip(tr("FM: 46 t/m 327,1 MHz. AM: 5 t/m 32766 kHz. Boven 210,3 MHz ontvangt de tuner niet overal"));
    unit = new PanelChoice;
    unit->addItems({"MHz", "kHz"});
    unit->setAccessibleName(tr("Eenheid"));
    connect(unit, &QComboBox::currentIndexChanged, this, [this](int i) { frequency->setPlaceholderText(i ? "648" : decimal("98,0")); });
    frequency->setAccessibleName(tr("Frequentie"));
    frequency->setMaximumWidth(110);
    connect(frequency, &QLineEdit::returnPressed, this, &MainWindow::tuneText);
    auto *down = button("◀", [this] { step(-1); });
    auto *up = button("▶", [this] { step(1); });
    down->setAccessibleName(tr("Omlaag"));
    up->setAccessibleName(tr("Omhoog"));
    auto *first = new QHBoxLayout;
    first->addWidget(button(tr("◀◀ Zoek"), [this] { link.send("C1"); }));
    first->addWidget(down);
    first->addWidget(up);
    first->addWidget(button(tr("Zoek ▶▶"), [this] { link.send("C2"); }));
    first->addWidget(stepBox);
    first->addStretch();
    first->addWidget(frequency);
    first->addWidget(unit);
    first->addWidget(button(tr("Stem af"), [this] { tuneText(); }));

    mono = button(tr("Mono"), [this] { link.send(mono->isChecked() ? "B1" : "B0"); });
    // De knop zelf bepaalt wat we sturen: het antwoord van de firmware kan tot een seconde duren
    // G: eerste cijfer EQ, tweede iMS
    ims = button("iMS", [this] { link.send("G" + QByteArray::number(tuner.more.eq) + (ims->isChecked() ? "1" : "0")); });
    eq = button("EQ", [this] { link.send(QByteArray("G") + (eq->isChecked() ? "1" : "0") + QByteArray::number(tuner.more.ims)); });
    ims->setToolTip(tr("Onderdrukt storing door reflecties"));
    eq->setToolTip(tr("Kanaalequalizer"));
    mute = button(tr("Dempen"), [this] { link.send("Y" + QByteArray::number(mute->isChecked() ? 0 : volume->value())); });
    mono->setCheckable(true);
    ims->setCheckable(true);
    eq->setCheckable(true);
    mute->setCheckable(true);
    volume = new QSlider(Qt::Horizontal);
    volume->setRange(1, 100);
    volume->setMinimumWidth(90);
    volume->setValue(40);
    volume->setAccessibleName(tr("Volume"));
    volume->setToolTip(tr("Volume"));
    connect(volume, &QSlider::valueChanged, this, [this](int value) { if (tuner.on) link.send("Y" + QByteArray::number(value)); });
    bandwidth = new PanelChoice;
    bandwidth->setAccessibleName(tr("Bandbreedte"));
    connect(bandwidth, &QComboBox::activated, this, [this] { link.send("W" + bandwidth->currentData().toString().toLatin1()); });
    bandwidth->setMinimumContentsLength(21);
    modulation = new PanelChoice;
    for (auto m : {Tuner::WFM, Tuner::NFM, Tuner::AM, Tuner::SAM, Tuner::USB, Tuner::LSB, Tuner::CW, Tuner::RTTY, Tuner::PSK})
        modulation->addItem(tr("Modulatie: %1").arg(Tuner::modeName(m)), int(m));
    modulation->setAccessibleName(tr("Modulatie"));
    connect(modulation, &QComboBox::activated, this, [this] { link.send("m" + modulation->currentData().toString().toLatin1()); });
    scanButton = button(tr("Scan"), [this] { scan(); });
    scanRange = new PanelChoice;
    scanRange->addItem(tr("FM-band: 87,5 – 108 MHz"), QPoint(87500, 108000));
    scanRange->addItem(tr("3,5 meter: 74 – 87,5 MHz"), QPoint(74000, 87500));
    scanRange->addItem(tr("Oost-Europese FM: 65 – 74 MHz"), QPoint(65000, 74000));
    scanRange->addItem(tr("Onder FM: 46 – 87,5 MHz"), QPoint(46000, 87500));
    scanRange->addItem(tr("Boven FM: 108 – 210 MHz"), QPoint(108000, 210000));
    scanRange->addItem(tr("Alles: 46 – 327 MHz"), QPoint(46000, 327000));
    scanRange->setAccessibleName(tr("Bereik van de scan"));
    mpxButton = button(tr("MPX-grafiek"), [this] {
        mpxPlot->setVisible(mpxButton->isChecked());
        updateMpx();
    });
    mpxButton->setCheckable(true);
    mpxButton->setToolTip(tr("Een grote grafiek van het MPX-signaal onder in dit venster (alleen op FM)"));
    auto *second = new QHBoxLayout;
    first->setSpacing(6);
    second->setSpacing(6);
    second->addWidget(button("FM", [this] { link.send("M0"); }));
    auto *below = button(decimal("74–87,5"), [this] { tune(lowFM); });
    below->setToolTip(tr("De band onder FM (3,5 meter), op de laatste frequentie daar"));
    second->addWidget(below);
    second->addWidget(button("AM", [this] { link.send("M1"); }));
    for (auto *b : {mono, ims, eq, mute}) second->addWidget(b);
    second->addWidget(volume, 1);
    second->addWidget(bandwidth);
    auto *third = new QHBoxLayout;
    third->setSpacing(6);
    third->addWidget(modulation);
    third->addWidget(mpxButton);
    third->addStretch();
    third->addWidget(scanRange);
    third->addWidget(scanButton);
    rows->addLayout(first);
    rows->addLayout(second);
    rows->addLayout(third);
    return controls;
}

void MainWindow::buildMenus() {
    QMenu *file = menuBar()->addMenu(tr("&Tuner"));
    file->addAction(tr("&Nieuw venster"), QKeySequence::New, this, [] { newWindow(); });
    file->addAction(tr("Verbinden via net&werk…"), this, &MainWindow::askNetwork);
    nameAction = file->addAction(tr("N&aam geven…"), this, &MainWindow::askName);
    file->addAction(tr("&Kristal en D15…"), this, &MainWindow::showCrystal);
    file->addSeparator();
    file->addAction(tr("Venster &sluiten"), QKeySequence::Close, this, &QWidget::close);
    auto *quit = file->addAction(tr("A&fsluiten"), QKeySequence::Quit, this, &QWidget::close);
    quit->setMenuRole(QAction::QuitRole);

    QMenu *view = menuBar()->addMenu(tr("&Beeld"));
    compact = view->addAction(tr("Alleen &display"));
    compact->setCheckable(true);
    compact->setShortcut(QKeySequence("Ctrl+D"));
    connect(compact, &QAction::toggled, this, &MainWindow::setCompact);
    onTop = view->addAction(tr("Altijd &bovenop"));
    onTop->setCheckable(true);
    connect(onTop, &QAction::toggled, this, [this](bool on) {
        setWindowFlag(Qt::WindowStaysOnTopHint, on);
        show();
    });
    mirror = view->addAction(tr("&Scherm van de tuner"));
    mirror->setCheckable(true);
    mirror->setChecked(true);
    connect(mirror, &QAction::toggled, this, [this](bool on) {
        if (!tuner.on) return;
        if (on) return askScreen();
        mirrored = false;
        screenWait.stop();
        stage = Idle;
        showScreen(false);
        link.send("s0");                                     // De tuner gaat daarna terug naar de gewone snelheid
        link.setSpeed(115200);
    });
    showPlot = view->addAction(tr("&Bandscan"));
    showPlot->setCheckable(true);
    connect(showPlot, &QAction::toggled, this, [this](bool on) { plot->setVisible(on && !compact->isChecked()); });
    showLog = view->addAction(tr("&Ruwe gegevens"));
    showLog->setCheckable(true);
    connect(showLog, &QAction::toggled, this, [this](bool on) { log->setVisible(on && !compact->isChecked()); });
    view->addSeparator();
    QMenu *languages = view->addMenu("Language / Taal");     // In beide talen, om hem altijd terug te kunnen vinden
    auto *group = new QActionGroup(this);
    const QString now = Language::saved();
    for (const auto &[code, text] : {std::pair<QString, QString>{"en", "English"}, {"nl", "Nederlands"}}) {
        QAction *choice = languages->addAction(text);
        choice->setObjectName("language-" + code);
        choice->setCheckable(true);
        choice->setChecked(code == now);
        group->addAction(choice);
        connect(choice, &QAction::triggered, this, [this, code = code] {
            if (code == Language::saved()) return;
            Language::save(code);
            emit languageChosen(code);
        });
    }
}

void MainWindow::setCompact(bool on) {
    for (QWidget *widget : {bar, controls, static_cast<QWidget *>(statusBar())}) widget->setVisible(!on);
    plot->setVisible(!on && showPlot->isChecked());
    log->setVisible(!on && showLog->isChecked());
    mpxPlot->setVisible(!on && mpxButton->isChecked());
    keyRow->setVisible(!on && stage == Mirroring);
    updateMpx();
    centralWidget()->layout()->setContentsMargins(on ? QMargins() : QMargins(9, 9, 9, 9));
    if (on) {
        const int w = (stage == Mirroring ? static_cast<QWidget *>(screen) : display)->width();
        QTimer::singleShot(0, this, [this, w] { resize(w, w * 3 / 4 + height() - centralWidget()->height()); });
    } else {
        resize(width(), std::max(height(), 760));
    }
}

void MainWindow::showMpx() {
    mpxButton->setChecked(true);
    mpxPlot->show();
    updateMpx();
}

MainWindow::Session MainWindow::session() const {
    Session s = last;
    if (!link.isOpen()) s.port = s.host = QString();
    s.name = name;
    s.step = stepBox->currentIndex();
    s.mpx = mpxButton->isChecked();
    s.compact = compact->isChecked();
    s.onTop = onTop->isChecked();
    s.geometry = saveGeometry();
    return s;
}

void MainWindow::resume(const Session &s) {
    if (s.compact) compact->setChecked(true);
    if (s.onTop) onTop->setChecked(true);
    stepBox->setCurrentIndex(s.step);
    if (!s.port.isEmpty()) connectSerial(s.port);
    else if (!s.host.isEmpty()) connectNetwork(s.host, s.netPort, s.password);
    if (s.mpx) { mpxButton->setChecked(true); mpxPlot->setVisible(!s.compact); updateMpx(); }
    if (!s.name.isEmpty()) setName(s.name);
    QTimer::singleShot(0, this, [this, was = s.geometry] { restoreGeometry(was); });   // Na de maat die compact zelf kiest
}

void MainWindow::newWindow() {
    const QString program = QCoreApplication::applicationFilePath();
#ifdef Q_OS_MACOS
    const QString bundle = QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../..");
    if (bundle.endsWith(".app")) {
        QProcess::startDetached("/usr/bin/open", {"-n", bundle});
        return;
    }
#endif
    QProcess::startDetached(program, {});
}

void MainWindow::refreshPorts() {
    if (link.isOpen()) return;
    if (source->view()->isVisible()) return;
    QStringList list;
    QStringList labels;
    QSettings settings;
    for (const auto &info : QSerialPortInfo::availablePorts()) {
        // macOS noemt elke poort twee keer, en heeft ook poorten die geen USB zijn
        if (!info.hasVendorIdentifier() || info.portName().startsWith("tty.")) continue;
        const QString known = settings.value("tuners/usb-" + info.portName() + "/name").toString();
        QString label = known.isEmpty() ? info.portName() : known + " – " + info.portName();
        if (known.isEmpty() && !info.description().isEmpty()) label += " (" + info.description() + ")";
        const bool busy = Link::inUse(info.portName());
        if (busy) label += tr(" – open in ander venster");
        list << (busy ? "-" : "+") + info.portName();
        labels << label;
    }
    if (list == portList && source->count()) return;
    const bool network = source->count() && source->currentData().toString().isEmpty();
    const QString current = source->currentData().toString();
    portList = list;
    source->clear();
    int free = -1;
    for (int i = 0; i < list.size(); i++) {
        source->addItem(labels[i], list[i].mid(1));
        if (free < 0 && list[i].startsWith('+')) free = i;
    }
    if (list.isEmpty()) source->addItem(tr("Geen USB-tuner gevonden – sluit er een aan"), "none");
    source->addItem(tr("Netwerk (wifi of simulator)…"), "");
    const int same = source->findData(current);
    const bool usable = same >= 0 && same < list.size() && list[same].startsWith('+');
    if (list.isEmpty()) source->setCurrentIndex(network ? 1 : 0);
    else source->setCurrentIndex(usable ? same : free >= 0 ? free : int(list.size()));
}

void MainWindow::toggleConnection() {
    if (link.isOpen()) {
        link.close();
        finish(tr("Niet verbonden"));
    } else if (const QString port = source->currentData().toString(); port == "none") {
        status(tr("De computer ziet geen tuner. Controleer de kabel (niet alleen een laadkabel) en of de tuner aan staat."));
    } else if (!port.isEmpty()) {
        connectSerial(port);
    } else {
        askNetwork();
    }
}

void MainWindow::begin(const QString &key, const QString &label) {
    if (link.isOpen()) link.close();
    knock.stop();
    tuner.reset();
    damaged = missed = 0;
    mirrored = false;
    stage = Idle;
    screenWait.stop();
    showScreen(false);
    target = "tuners/" + key;
    targetLabel = label;
    QSettings settings;
    if (const QString known = settings.value(target + "/name").toString(); !known.isEmpty()) name = known;
    {
        const QSignalBlocker quiet(volume);
        volume->setValue(settings.value(target + "/volume", 40).toInt());
    }
    display->setMessage(tr("Verbinden..."));
    toggle->setText(tr("Verbreken"));
    source->setEnabled(false);
    scanButton->setEnabled(true);
    status(tr("%1: verbinden…").arg(label));
}

void MainWindow::connectSerial(const QString &port) {
    begin("usb-" + port.section('/', -1), port.section('/', -1));
    last = {};
    last.port = port;
    link.openSerial(port);
    updateControls();
}

void MainWindow::connectNetwork(const QString &host, quint16 port, const QString &password) {
    begin(QString("net-%1:%2").arg(host).arg(port), QString("%1:%2").arg(host).arg(port));
    last = {};
    last.host = host;
    last.netPort = port;
    last.password = password;
    link.openNetwork(host, port, password);
    updateControls();
}

void MainWindow::finish(const QString &text) {
    if (!target.isEmpty()) QSettings().setValue(target + "/volume", volume->value());
    knock.stop();
    tuner.reset();
    mirrored = false;
    stage = Idle;
    screenWait.stop();
    silence.stop();
    showScreen(false);
    target.clear();
    name.clear();
    display->setMessage(tr("Geen verbinding"));
    toggle->setText(tr("Verbinden"));
    source->setEnabled(true);
    status(text);
    updateControls();
    refreshPorts();
}

void MainWindow::askNetwork() {
    QSettings settings;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Verbinden via netwerk"));
    auto *form = new QFormLayout(&dialog);
    auto *host = new QLineEdit(settings.value("host", "localhost").toString());
    auto *port = new QSpinBox;
    port->setRange(1, 65535);
    port->setValue(settings.value("port", 7373).toInt());
    auto *password = new QLineEdit;
    password->setEchoMode(QLineEdit::Password);
    form->addRow(tr("Adres"), host);
    form->addRow(tr("Poort"), port);
    form->addRow(tr("Wachtwoord"), password);
    auto *hint = new QLabel(tr("Simulator: localhost, 7373, wachtwoord \"password\""));
    form->addRow(hint);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Verbinden"));
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || host->text().trimmed().isEmpty()) return;
    settings.setValue("host", host->text().trimmed());
    settings.setValue("port", port->value());
    connectNetwork(host->text().trimmed(), quint16(port->value()), password->text());
}

void MainWindow::askName() {
    bool ok = false;
    const QString text = QInputDialog::getText(this, tr("Naam geven"), tr("Naam van deze tuner:"), QLineEdit::Normal, name, &ok);
    if (!ok) return;
    setName(text.trimmed());
    if (!target.isEmpty()) QSettings().setValue(target + "/name", name);
}

// Welk kristal de firmware bij de start koos, en of dat toeval was
void MainWindow::showCrystal() {
    if (tuner.on && !tuner.crystal.khz && stage != AskSpeed && stage != TrySpeed) {              // Nog een keer vragen
        QEventLoop wait;
        connect(&tuner, &Tuner::crystalKnown, &wait, &QEventLoop::quit);
        QTimer::singleShot(1500, &wait, &QEventLoop::quit);
        link.send("i");
        wait.exec(QEventLoop::ExcludeUserInputEvents);
    }
    const auto &c = tuner.crystal;
    QString text;
    if (!tuner.on) {
        text = tr("Verbind eerst met de tuner.");
    } else if (!c.khz) {
        text = tr("De tuner geeft hier geen antwoord op. Sluit een open menu op de tuner en probeer het opnieuw. Blijft dit zo, zet dan de nieuwste headless-firmware erop.");
    } else {
        text = tr("Gekozen kristal: %1 MHz").arg(QLocale().toString(c.khz / 1000., 'g', 5));
        if (c.adc >= 0) text += tr("\nMeting op D15 bij de start: %1 (van 0 tot 4095)").arg(c.adc);
        text += c.adc < 0 ? tr("\n\nDit staat vast in de firmware; D15 telt niet mee.")
              : c.open ? tr("\n\nD15 is niet aangesloten. De meting is dus toeval en kan na elke start anders zijn.")
                       : tr("\n\nEr zit een weerstand of draad op D15.");
        text += tr("\n\nIs de ontvangst nu goed? Dan is dit het kristal dat in de tuner zit. Zonder ontvangst is de keuze waarschijnlijk fout."
                   "\n\nVaste keuze zonder solderen: zet in src/config.h van de firmware #define TUNER_CRYSTAL %1 en flash opnieuw."
                   "\n\nOf met weerstanden op D15:"
                   "\n• 9,216 MHz: 10k naar GND\n• 4 MHz: 10k naar 3V3\n• 12 MHz: 22k naar 3V3 en 10k naar GND\n• 55,467 MHz: 10k naar 3V3 en 15k naar GND").arg(c.khz);
    }
    QMessageBox::information(this, tr("Kristal en D15"), text);
}

void MainWindow::setName(const QString &text) {
    name = text;
    updateTitle();
}

void MainWindow::updateTitle() {
    QStringList parts;
    if (!target.isEmpty()) parts << (name.isEmpty() ? targetLabel : name);
    else if (!name.isEmpty()) parts << name;
    if (tuner.on && tuner.khz) {
        parts << (tuner.isAM() ? QString("%1 kHz") : QString("%1 MHz")).arg(tuner.frequencyText());
        if (!tuner.isFM() && tuner.mode != Tuner::Unknown) parts << Tuner::modeName(tuner.mode);
        if (const QString station = tuner.stationName(); !station.isEmpty()) parts << station;
    }
    if (parts.isEmpty()) parts << "TEF6686 Display";
    const QString title = parts.join(" – ");
    if (title != windowTitle()) setWindowTitle(title);
}

void MainWindow::updateControls() {
    if (controls->isEnabled() != tuner.on) controls->setEnabled(tuner.on);
    nameAction->setEnabled(!target.isEmpty());
    mono->setChecked(tuner.mono);
    mute->setChecked(tuner.mute);
    ims->setChecked(tuner.more.ims);
    eq->setChecked(tuner.more.eq);
    ims->setEnabled(tuner.on && tuner.hasMore);              // Zonder de headless-firmware is de stand onbekend
    eq->setEnabled(tuner.on && tuner.hasMore);
    if (tuner.khz > 74000 && tuner.khz < 87500) lowFM = tuner.khz;
    if (tuner.khz && tuner.isAM() != wasAM) {                // De eenheid volgt de band
        wasAM = tuner.isAM();
        unit->setCurrentIndex(wasAM);
    }
    updateModes();
    updateMpx();
    if (plot->isVisible()) plot->update();
    updateTitle();
}

// Het spectrum kost veel van de USB-verbinding: alleen vragen als het te zien is
void MainWindow::updateMpx() {
    const bool wanted = tuner.on && tuner.khz && tuner.isFM() && mpxButton->isChecked() && !compact->isChecked();
    if (wanted != mpxOn) {
        mpxOn = wanted;
        tuner.mpx = {};
        link.send(wanted ? "p1" : "p0");
        if (wanted) mpxWait.start(); else mpxWait.stop();
        mpxPlot->setMessage(wanted ? tr("Meten…") : !tuner.on ? tr("Geen verbinding") : tr("Het MPX-signaal is er alleen op FM"));
    }
}

void MainWindow::updateModes() {
    const bool known = tuner.on && tuner.mode != Tuner::Unknown;
    modulation->setEnabled(known);
    modulation->setToolTip(!known ? tr("Zet eerst de nieuwste headless-firmware op de tuner")
                           : tuner.khz > 33000 && tuner.khz < 108000 ? tr("Onder 108 MHz kan de tuner alleen FM; de rest kan op AM en vanaf 108 MHz")
                                                                     : tr("Modulatie"));
    if (known) {
        auto *model = qobject_cast<QStandardItemModel *>(modulation->model());
        for (int i = 0; i < modulation->count(); i++) model->item(i)->setEnabled(tuner.offers(Tuner::Mode(modulation->itemData(i).toInt())));
        if (!modulation->view()->isVisible()) modulation->setCurrentIndex(modulation->findData(int(tuner.mode)));
    }
    if (bandwidth->view()->isVisible()) return;
    const QList<Filter> *lists[] = {nullptr, &AM_FILTERS, &WIDE_FILTERS, &SSB_FILTERS, &CW_FILTERS};
    const auto m = tuner.mode;
    const int kind = tuner.isFM() || !known ? 0 : m == Tuner::AM ? 1 : m == Tuner::SAM || m == Tuner::NFM ? 2 : m == Tuner::USB || m == Tuner::LSB ? 3 : 4;
    if (kind != filterKind) {
        filterKind = kind;
        bandwidth->clear();
        if (kind) for (const Filter &f : *lists[kind]) bandwidth->addItem(tr("Bandbreedte: %1 kHz").arg(decimal(f.khz)), BANDWIDTHS[f.choice] * 1000);
        else for (int khz : BANDWIDTHS) bandwidth->addItem(khz ? tr("Bandbreedte: %1 kHz").arg(khz) : tr("Bandbreedte: auto"), khz * 1000);
    }
    if (tuner.hasMore && tuner.more.bwSet >= 0 && tuner.more.bwSet < int(std::size(BANDWIDTHS)))
        if (const int at = bandwidth->findData(BANDWIDTHS[tuner.more.bwSet] * 1000); at >= 0) bandwidth->setCurrentIndex(at);
}

void MainWindow::status(const QString &text) { statusText->setText(text); }

void MainWindow::tune(int khz) { link.send("T" + QByteArray::number(khz)); }

// In stappen van 10 Hz. Het commando t werkt alleen binnen de band; anders op de hele kHz
void MainWindow::tuneFine(qint64 tens) {
    const qint64 low = tuner.isAir() ? 10800000 : 180000, high = tuner.isAir() ? 32710000 : 3276600;
    if (tuner.canTuneFine() && tens >= low && tens <= high) link.send("t" + QByteArray::number(tens));
    else tune(int((tens + 50) / 100));
}

void MainWindow::tuneText() {
    bool ok = false;
    const double value = frequency->text().trimmed().replace(',', '.').toDouble(&ok);
    const double khz = unit->currentIndex() ? value : value * 1000;
    if (!ok || khz < 5 || khz > 327100 || (khz > 32766 && khz < 46000)) {
        status(tr("De tuner kan 5 t/m 32766 kHz (AM) en 46 t/m 327,1 MHz (FM)"));
        return;
    }
    tuneFine(std::llround(khz * 100));
}

void MainWindow::step(int direction) {
    if (!tuner.on || !tuner.khz) return;
    const int khz = tuner.khz, chosen = stepBox->currentIndex();
    if (chosen) {
        int size = tuner.isFM() ? 10 : 1;
        for (int i = 1; i < chosen; i++) size *= 10;
        tuneFine((khz + direction * size) * 100LL + tuner.fine);
    } else if (!tuner.isFM() && tuner.isSSB()) {             // 100 Hz
        tuneFine(khz * 100LL + tuner.fine + direction * 10);
    } else if (tuner.isAir()) {                              // Naar het volgende kanaal: NFM 12,5 kHz, AM 25 kHz
        const qint64 raster = tuner.mode == Tuner::NFM ? 1250 : 2500, now = khz * 100LL + tuner.fine;
        tuneFine(direction > 0 ? (now / raster + 1) * raster : (now - 1) / raster * raster);
    } else if (tuner.isAM()) {
        tune(khz + direction * (khz < 1800 ? 9 : 5));
    } else {
        tune(direction > 0 ? (khz / 100 + 1) * 100 : (khz - 1) / 100 * 100);
    }
}

void MainWindow::scan() {
    scanButton->setEnabled(false);
    const QPoint range = scanRange->currentData().toPoint();
    status(range.y() - range.x() > 50000 ? tr("Bezig met scannen, dit kan een minuut duren…") : tr("Bezig met scannen…"));
    link.send("Sa" + QByteArray::number(range.x()));
    link.send("Sb" + QByteArray::number(range.y()));
    for (const char *command : {"Sc100", "Sw0", "S"}) link.send(command);
}

void MainWindow::closeEvent(QCloseEvent *event) {
    QSettings settings;
    if (!compact->isChecked()) settings.setValue("size", size());
    settings.setValue("plot", showPlot->isChecked());
    if (!target.isEmpty()) settings.setValue(target + "/volume", volume->value());
    link.close();
    event->accept();
}
