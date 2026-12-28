#include "fingerprint-pane.hpp"

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVBoxLayout>

#include "choices.hpp"
#include "pane-parts.hpp"

namespace
{
const QStringList& knownFingers()
{
    static const QStringList fingers = {
        QStringLiteral("right-index-finger"),
        QStringLiteral("right-thumb"),
        QStringLiteral("right-middle-finger"),
        QStringLiteral("right-ring-finger"),
        QStringLiteral("right-little-finger"),
        QStringLiteral("left-index-finger"),
        QStringLiteral("left-thumb"),
        QStringLiteral("left-middle-finger"),
        QStringLiteral("left-ring-finger"),
        QStringLiteral("left-little-finger"),
    };
    return fingers;
}

QString currentUserName()
{
    QString user = qEnvironmentVariable("USER");
    if (user.isEmpty())
        user = qEnvironmentVariable("LOGNAME");
    if (user.isEmpty())
    {
        QProcess p;
        p.start(QStringLiteral("id"), {QStringLiteral("-un")});
        p.waitForFinished(1500);
        user = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    }
    return user;
}

// Python helper passed to pkexec so PAM edits happen atomically with backups
// and zero shell interpolation.
const char kPamHelperScript[] = R"PY(
import pathlib, re, shutil, sys

service, mode = sys.argv[1], sys.argv[2]
allowed = {"sddm", "sudo", "polkit-1"}
if service not in allowed or mode not in ("enable", "disable"):
    sys.stderr.write("Invalid arguments\n")
    sys.exit(2)

etc_path = pathlib.Path("/etc/pam.d") / service
vendor_path = pathlib.Path("/usr/lib/pam.d") / service
bak_path = pathlib.Path(f"/etc/pam.d/{service}.mavernix-bak")

if not etc_path.exists():
    if vendor_path.exists():
        etc_path.write_text(vendor_path.read_text(encoding="utf-8"), encoding="utf-8")
    else:
        sys.stderr.write(f"PAM file not found: {etc_path}\n")
        sys.exit(1)

if not bak_path.exists():
    shutil.copy2(etc_path, bak_path)

raw = etc_path.read_text(encoding="utf-8")
lines = raw.splitlines(keepends=True)

BEGIN = "# mavernix-fingerprint-begin"
END = "# mavernix-fingerprint-end"

cleaned = []
in_block = False
for line in lines:
    stripped = line.strip()
    if stripped == BEGIN:
        in_block = True
        continue
    if stripped == END:
        in_block = False
        continue
    if in_block:
        continue
    if mode == "disable" and re.match(r"^-?auth\s+.*\bpam_fprintd\.so\b", stripped):
        continue
    cleaned.append(line)

if mode == "enable":
    already = any(re.match(r"^-?auth\s+.*\bpam_fprintd\.so\b", l.strip()) for l in cleaned)
    if not already:
        if service == "sddm":
            block = [
                f"{BEGIN}\n",
                "auth        [success=1 new_authtok_reqd=1 default=ignore] pam_unix.so try_first_pass likeauth nullok\n",
                "auth        sufficient  pam_fprintd.so\n",
                f"{END}\n",
            ]
        else:
            block = [
                f"{BEGIN}\n",
                "auth        sufficient  pam_fprintd.so\n",
                f"{END}\n",
            ]
        insert_at = None
        for idx, line in enumerate(cleaned):
            if re.match(r"^-?auth\s+", line.strip()):
                insert_at = idx
                break
        if insert_at is None:
            for idx, line in enumerate(cleaned):
                if line.strip() and not line.lstrip().startswith("#"):
                    insert_at = idx
                    break
        if insert_at is None:
            cleaned.extend(block)
        else:
            cleaned = cleaned[:insert_at] + block + cleaned[insert_at:]

tmp = etc_path.with_suffix(".mavernix-tmp")
tmp.write_text("".join(cleaned), encoding="utf-8")
shutil.copymode(etc_path, tmp)
tmp.replace(etc_path)
)PY";

// Draws crisp concentric fingerprint arcs inside `rect`.
void paintFingerprintGlyph(QPainter& p, const QRectF& rect, const QColor& color, qreal penWidth)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(color, penWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    QPainterPath clip;
    clip.addEllipse(rect);
    p.setClipPath(clip);

    const QPointF c = rect.center() + QPointF(0, rect.height() * 0.04);
    const qreal s = rect.width() / 64.0;
    const struct
    {
        qreal rx;
        qreal ry;
        qreal startDeg;
        qreal spanDeg;
    } arcs[] = {
        {6, 9, -20, 215},
        {11, 14, -40, 240},
        {16, 19, -55, 265},
        {21, 24, -65, 285},
        {26, 29, -50, 120},
        {26, 29, 95, 165},
        {31, 34, -30, 90},
        {31, 34, 110, 130},
    };
    for (const auto& a : arcs)
    {
        const QRectF r(c.x() - a.rx * s, c.y() - a.ry * s, a.rx * 2 * s, a.ry * 2 * s);
        p.drawArc(r, int(a.startDeg * 16), int(a.spanDeg * 16));
    }
    p.drawLine(QPointF(c.x(), c.y() - 3 * s), QPointF(c.x(), c.y() + 14 * s));
    p.restore();
}

// Large left-column circular white disc with crimson fingerprint (or theme art).
class FingerprintHero : public QWidget
{
  public:
    explicit FingerprintHero(const QString& themeDir, QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedSize(124, 124);
        if (!themeDir.isEmpty())
        {
            const QString hi = themeDir + QStringLiteral("/images/dialog/fingerprint@2x.png");
            const QString lo = themeDir + QStringLiteral("/images/dialog/fingerprint.png");
            if (QFileInfo::exists(hi))
                art = QPixmap(hi);
            else if (QFileInfo::exists(lo))
                art = QPixmap(lo);
        }
    }

  protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const QRectF disc(6, 5, 112, 112);
        // Soft drop shadow
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 26));
        p.drawEllipse(disc.translated(0, 2));

        // White disc with subtle border
        p.setBrush(QColor(246, 246, 248));
        p.setPen(QPen(QColor(0, 0, 0, 32), 1.0));
        p.drawEllipse(disc);

        const QRectF inner = disc.adjusted(14, 14, -14, -14);
        if (!art.isNull())
        {
            p.drawPixmap(inner.toRect(), art);
        }
        else
        {
            paintFingerprintGlyph(p, inner, QColor(235, 38, 92), 3.1);
        }
    }

  private:
    QPixmap art;
};

// Enrolled finger tile with hover-revealed remove badge.
class FingerTile : public QWidget
{
  public:
    FingerTile(const QString& fingerId, const QString& label, std::function<void()> onRemove,
        QWidget* parent = nullptr)
        : QWidget(parent), m_label(label), m_onRemove(std::move(onRemove))
    {
        setFixedSize(96, 92);
        setMouseTracking(true);

        m_remove = new QPushButton(QStringLiteral("×"), this);
        m_remove->setFixedSize(18, 18);
        m_remove->move(64, 4);
        m_remove->setToolTip(QStringLiteral("Remove %1").arg(label));
        m_remove->setStyleSheet(QStringLiteral(
            "QPushButton { background: #666666; color: white; border: none; border-radius: 9px;"
            " font-weight: bold; font-size: 12px; padding: 0; }"
            "QPushButton:hover { background: #d93025; }"));
        m_remove->setVisible(false);
        connect(m_remove, &QPushButton::clicked, this, [this]() {
            if (m_onRemove)
                m_onRemove();
        });
        Q_UNUSED(fingerId);
    }

  protected:
    void enterEvent(QEnterEvent*) override
    {
        m_remove->setVisible(true);
        update();
    }
    void leaveEvent(QEvent*) override
    {
        m_remove->setVisible(false);
        update();
    }
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const bool dark = palette().window().color().lightness() < 128;
        const QColor glyphColor = dark ? QColor(186, 186, 192) : QColor(126, 126, 132);
        const QRectF circle(19, 6, 58, 58);
        paintFingerprintGlyph(p, circle.adjusted(3, 3, -3, -3), glyphColor, 2.0);

        p.setPen(palette().color(QPalette::WindowText));
        QFont f = font();
        f.setPointSize(std::max(9, f.pointSize() - 1));
        p.setFont(f);
        p.drawText(QRect(0, 68, width(), 22), Qt::AlignHCenter | Qt::AlignTop, m_label);
    }

  private:
    QString m_label;
    std::function<void()> m_onRemove;
    QPushButton* m_remove = nullptr;
};

// Circular '+' button matching macOS "Add a fingerprint".
class AddFingerTile : public QAbstractButton
{
  public:
    explicit AddFingerTile(const QString& label, QWidget* parent = nullptr) : QAbstractButton(parent), m_label(label)
    {
        setFixedSize(96, 92);
        setCursor(Qt::PointingHandCursor);
    }

  protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const bool dark = palette().window().color().lightness() < 128;
        const QRectF circle(19, 6, 58, 58);

        p.setOpacity(isEnabled() ? 1.0 : 0.45);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, dark ? 55 : 22));
        p.drawEllipse(circle.translated(0, 1.5));

        const QColor bg = isDown() ? (dark ? QColor(72, 72, 76) : QColor(232, 232, 236))
                                   : (dark ? QColor(88, 88, 92) : QColor(255, 255, 255));
        p.setBrush(bg);
        p.setPen(QPen(dark ? QColor(255, 255, 255, 42) : QColor(0, 0, 0, 32), 1.0));
        p.drawEllipse(circle);

        const QColor plusColor = dark ? QColor(220, 220, 224) : QColor(115, 115, 120);
        p.setPen(QPen(plusColor, 2.2, Qt::SolidLine, Qt::RoundCap));
        const QPointF c = circle.center();
        p.drawLine(QPointF(c.x() - 10, c.y()), QPointF(c.x() + 10, c.y()));
        p.drawLine(QPointF(c.x(), c.y() - 10), QPointF(c.x(), c.y() + 10));

        p.setPen(palette().color(QPalette::WindowText));
        QFont f = font();
        f.setPointSize(std::max(9, f.pointSize() - 1));
        p.setFont(f);
        p.drawText(QRect(0, 68, width(), 22), Qt::AlignHCenter | Qt::AlignTop, m_label);
    }

  private:
    QString m_label;
};
} // namespace

FingerprintPane::FingerprintPane(Choices& choices, QWidget* parent) : QWidget(parent), choices(choices)
{
    const QVariantMap words = choices.configTable(QStringLiteral("settings")).value(QStringLiteral("words")).toMap();
    fp_name = words.value(QStringLiteral("fingerprint_title"), QStringLiteral("Fingerprint")).toString();
    fp_user = currentUserName();
    fp_tools_available = !QStandardPaths::findExecutable(QStringLiteral("fprintd-list")).isEmpty()
        && !QStandardPaths::findExecutable(QStringLiteral("fprintd-enroll")).isEmpty()
        && !QStandardPaths::findExecutable(QStringLiteral("fprintd-delete")).isEmpty();

    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(20, 20, 24, 20);
    root->setSpacing(24);

    // Left column: large circular fingerprint hero emblem.
    auto* left = new QVBoxLayout;
    left->setContentsMargins(16, 12, 8, 0);
    left->addWidget(new FingerprintHero(choices.themeDirectory()), 0, Qt::AlignHCenter | Qt::AlignTop);
    left->addStretch(1);
    root->addLayout(left, 0);

    // Right column: intro, enrolled finger tiles + '+', and "Use <name> for:" checkboxes.
    auto* right = new QVBoxLayout;
    right->setSpacing(14);

    auto* intro = new QLabel(
        QStringLiteral("%1 lets you use your fingerprint to unlock this computer and authenticate system prompts.")
            .arg(fp_name));
    intro->setWordWrap(true);
    intro->setMaximumWidth(400);
    right->addWidget(intro);

    tiles_container = new QWidget;
    tiles_container->setMinimumWidth(340);
    right->addWidget(tiles_container);

    fp_status = new QLabel(QStringLiteral("Checking fingerprint sensor…"));
    fp_status->setWordWrap(true);
    fp_status->setFont(scaled_font(fp_status->font(), small_words_scale));
    fp_status->setEnabled(false);
    right->addWidget(fp_status);

    auto* use_heading = new QLabel(QStringLiteral("Use %1 for:").arg(fp_name));
    QFont hf = use_heading->font();
    hf.setBold(true);
    use_heading->setFont(hf);
    right->addWidget(use_heading);

    auto* checks = new QVBoxLayout;
    checks->setContentsMargins(12, 0, 0, 0);
    checks->setSpacing(6);

    fp_lock_screen = new QCheckBox(QStringLiteral("Unlocking this computer"));
    fp_pam_sddm = new QCheckBox(QStringLiteral("Login screen (SDDM)"));
    fp_pam_sddm->setToolTip(
        QStringLiteral("On SDDM, type your password normally or press Enter with an empty password to scan."));
    fp_pam_polkit = new QCheckBox(QStringLiteral("System authentication (Polkit)"));
    fp_pam_sudo = new QCheckBox(QStringLiteral("Administrator commands (sudo)"));

    checks->addWidget(fp_lock_screen);
    checks->addWidget(fp_pam_sddm);
    checks->addWidget(fp_pam_polkit);
    checks->addWidget(fp_pam_sudo);
    right->addLayout(checks);

    fp_pam_note = new QLabel;
    fp_pam_note->setWordWrap(true);
    fp_pam_note->setFont(scaled_font(fp_pam_note->font(), small_words_scale));
    fp_pam_note->setEnabled(false);
    fp_pam_note->setVisible(false);
    right->addWidget(fp_pam_note);

    right->addStretch(1);
    root->addLayout(right, 1);

    connect(fp_lock_screen, &QCheckBox::toggled, this, [this](bool on) {
        if (!loading)
            this->choices.set(QStringLiteral("lock"), QStringLiteral("fingerprint_unlock"), on);
    });
    connect(fp_pam_sddm, &QCheckBox::toggled, this, [this](bool on) {
        if (!loading)
            setPamServiceEnabled(QStringLiteral("sddm"), on);
    });
    connect(fp_pam_polkit, &QCheckBox::toggled, this, [this](bool on) {
        if (!loading)
        {
            this->choices.set(QStringLiteral("authentication"), QStringLiteral("fingerprint_unlock"), on);
            setPamServiceEnabled(QStringLiteral("polkit-1"), on);
        }
    });
    connect(fp_pam_sudo, &QCheckBox::toggled, this, [this](bool on) {
        if (!loading)
            setPamServiceEnabled(QStringLiteral("sudo"), on);
    });

    rebuildTiles();
    refreshFingerprint();
    refreshPamState();
}

void FingerprintPane::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refreshFingerprint();
    refreshPamState();
}

void FingerprintPane::rebuildTiles()
{
    if (QLayout* old = tiles_container->layout())
    {
        while (QLayoutItem* item = old->takeAt(0))
        {
            if (QWidget* w = item->widget())
                w->deleteLater();
            delete item;
        }
        delete old;
    }

    auto* grid = new QGridLayout(tiles_container);
    grid->setContentsMargins(0, 4, 0, 4);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(10);

    const int cols = 3;
    int idx = 0;
    for (const QString& f : std::as_const(fp_enrolled))
    {
        const QString fingerId = f;
        auto* tile = new FingerTile(fingerId, prettyFingerName(fingerId),
            [this, fingerId]() { removeFinger(fingerId); }, tiles_container);
        grid->addWidget(tile, idx / cols, idx % cols);
        ++idx;
    }

    auto* addTile = new AddFingerTile(QStringLiteral("Add a fingerprint"), tiles_container);
    addTile->setEnabled(fp_device_ready);
    connect(addTile, &QAbstractButton::clicked, this, &FingerprintPane::openEnrollDialog);
    grid->addWidget(addTile, idx / cols, idx % cols);
    grid->setColumnStretch(cols, 1);
}

QString FingerprintPane::prettyFingerName(const QString& id)
{
    QStringList parts = id.split(QLatin1Char('-'), Qt::SkipEmptyParts);
    for (QString& part : parts)
    {
        if (!part.isEmpty())
            part[0] = part[0].toUpper();
    }
    return parts.join(QLatin1Char(' ')).replace(QStringLiteral(" Finger"), QString());
}

bool FingerprintPane::pamFileHasFprintd(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    static const QRegularExpression re(QStringLiteral("^\\s*-?auth\\s+.*\\bpam_fprintd\\.so\\b"));
    while (!file.atEnd())
    {
        const QString line = QString::fromUtf8(file.readLine());
        if (re.match(line).hasMatch())
            return true;
    }
    return false;
}

void FingerprintPane::refreshPamState()
{
    const bool globalEnabled = pamFileHasFprintd(QStringLiteral("/etc/pam.d/system-auth"));
    const bool sddmOn = pamFileHasFprintd(QStringLiteral("/etc/pam.d/sddm"));
    const bool sudoOn = pamFileHasFprintd(QStringLiteral("/etc/pam.d/sudo"));
    const QString polkitPath = QFile::exists(QStringLiteral("/etc/pam.d/polkit-1"))
        ? QStringLiteral("/etc/pam.d/polkit-1")
        : QStringLiteral("/usr/lib/pam.d/polkit-1");
    const bool polkitOn = pamFileHasFprintd(polkitPath);

    const bool canEdit = !QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty()
        && !QStandardPaths::findExecutable(QStringLiteral("python3")).isEmpty()
        && QFile::exists(QStringLiteral("/usr/lib/security/pam_fprintd.so"));

    loading = true;
    const QVariant lockVal = choices.current(QStringLiteral("lock"), QStringLiteral("fingerprint_unlock"));
    fp_lock_screen->setChecked(lockVal.isValid() ? lockVal.toBool() : false);
    fp_lock_screen->setEnabled(fp_tools_available);
    fp_pam_sddm->setChecked(sddmOn);
    fp_pam_sudo->setChecked(sudoOn || globalEnabled);
    fp_pam_polkit->setChecked(polkitOn || globalEnabled);
    fp_pam_sddm->setEnabled(canEdit);
    fp_pam_sudo->setEnabled(canEdit && !globalEnabled);
    fp_pam_polkit->setEnabled(canEdit && !globalEnabled);
    loading = false;

    if (!QFile::exists(QStringLiteral("/usr/lib/security/pam_fprintd.so")))
    {
        fp_pam_note->setText(QStringLiteral("Install the fprintd package to enable PAM fingerprint login."));
        fp_pam_note->setVisible(true);
    }
    else if (globalEnabled)
    {
        fp_pam_note->setText(QStringLiteral("pam_fprintd.so is currently enabled globally in /etc/pam.d/system-auth."));
        fp_pam_note->setVisible(true);
    }
    else
    {
        fp_pam_note->setVisible(false);
    }
}

void FingerprintPane::setPamServiceEnabled(const QString& service, bool enable)
{
    const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    const QString python = QStandardPaths::findExecutable(QStringLiteral("python3"));
    if (pkexec.isEmpty() || python.isEmpty())
    {
        refreshPamState();
        return;
    }

    QProcess proc;
    proc.start(pkexec, {python, QStringLiteral("-c"), QString::fromUtf8(kPamHelperScript),
                           service, enable ? QStringLiteral("enable") : QStringLiteral("disable")});
    proc.waitForFinished(60000);
    if (proc.exitCode() != 0 && proc.exitCode() != 126 && proc.exitCode() != 127)
    {
        const QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        if (!err.isEmpty())
            QMessageBox::warning(this, fp_name,
                QStringLiteral("Could not update /etc/pam.d/%1:\n%2").arg(service, err));
    }
    refreshPamState();
}

void FingerprintPane::refreshFingerprint()
{
    if (!fp_tools_available)
    {
        fp_device_ready = false;
        fp_enrolled.clear();
        rebuildTiles();
        fp_status->setText(QStringLiteral("Fingerprint support requires the fprintd package."));
        fp_status->setVisible(true);
        return;
    }

    if (fp_list_proc != nullptr && fp_list_proc->state() != QProcess::NotRunning)
        return;

    if (fp_list_proc == nullptr)
    {
        fp_list_proc = new QProcess(this);
        connect(fp_list_proc, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus) {
            const QString out = QString::fromUtf8(fp_list_proc->readAllStandardOutput());
            const QString err = QString::fromUtf8(fp_list_proc->readAllStandardError());
            const QString combined = out + QLatin1Char('\n') + err;

            QStringList fingers;
            static const QRegularExpression fingerRe(QStringLiteral("^\\s*-\\s*(?:#\\d+:\\s*)?([a-z]+-[a-z-]+)\\s*$"));
            for (const QString& line : combined.split(QLatin1Char('\n')))
            {
                const auto m = fingerRe.match(line);
                if (m.hasMatch())
                    fingers.append(m.captured(1));
            }

            const bool noDevice =
                exitCode != 0 || combined.contains(QStringLiteral("No devices available"), Qt::CaseInsensitive);
            fp_device_ready = !noDevice;
            fp_enrolled = fingers;
            rebuildTiles();

            if (noDevice)
            {
                fp_status->setText(QStringLiteral("No fingerprint reader detected."));
                fp_status->setVisible(true);
            }
            else
            {
                fp_status->setVisible(false);
            }
        });
    }

    fp_list_proc->start(QStringLiteral("fprintd-list"), {fp_user});
}

void FingerprintPane::openEnrollDialog()
{
    if (!fp_device_ready)
        return;

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Add a Fingerprint"));
    dlg.setMinimumWidth(360);

    auto* layout = new QVBoxLayout(&dlg);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);

    auto* fingerRow = new QHBoxLayout;
    fingerRow->addWidget(new QLabel(QStringLiteral("Finger:")));
    auto* combo = new QComboBox;
    int defaultIdx = 0;
    bool foundDefault = false;
    for (int i = 0; i < knownFingers().size(); ++i)
    {
        const QString& id = knownFingers()[i];
        const bool already = fp_enrolled.contains(id);
        combo->addItem(already ? prettyFingerName(id) + QStringLiteral(" (replace)") : prettyFingerName(id), id);
        if (!already && !foundDefault)
        {
            defaultIdx = i;
            foundDefault = true;
        }
    }
    combo->setCurrentIndex(defaultIdx);
    fingerRow->addWidget(combo, 1);
    layout->addLayout(fingerRow);

    auto* instructions = new QLabel(
        QStringLiteral("Choose a finger and click Start, then lift and rest your finger repeatedly on the sensor."));
    instructions->setWordWrap(true);
    layout->addWidget(instructions);

    auto* progress = new QProgressBar;
    progress->setRange(0, 5);
    progress->setValue(0);
    progress->setTextVisible(false);
    layout->addWidget(progress);

    auto* buttons = new QDialogButtonBox;
    auto* startBtn = buttons->addButton(QStringLiteral("Start"), QDialogButtonBox::AcceptRole);
    auto* cancelBtn = buttons->addButton(QDialogButtonBox::Cancel);
    layout->addWidget(buttons);

    auto* enrollProc = new QProcess(&dlg);
    int stages = 0;
    bool finished = false;

    auto handleOutput = [&]() {
        const QString text = QString::fromUtf8(enrollProc->readAllStandardOutput())
            + QLatin1Char('\n') + QString::fromUtf8(enrollProc->readAllStandardError());
        for (const QString& line : text.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
        {
            if (line.contains(QStringLiteral("enroll-stage-passed")))
            {
                stages += 1;
                if (stages > progress->maximum())
                    progress->setMaximum(stages + 1);
                progress->setValue(stages);
                instructions->setText(QStringLiteral("Scan %1 captured. Lift and touch the sensor again.").arg(stages));
            }
            else if (line.contains(QStringLiteral("enroll-retry-scan")))
            {
                instructions->setText(QStringLiteral("Could not read clearly — please try touching the sensor again."));
            }
            else if (line.contains(QStringLiteral("enroll-swipe-too-short")))
            {
                instructions->setText(QStringLiteral("Contact was too brief — hold your finger steady on the sensor."));
            }
            else if (line.contains(QStringLiteral("enroll-finger-not-centered")))
            {
                instructions->setText(QStringLiteral("Center your finger on the sensor and try again."));
            }
            else if (line.contains(QStringLiteral("enroll-remove-and-retry")))
            {
                instructions->setText(QStringLiteral("Lift your finger off the sensor, then place it down again."));
            }
            else if (line.contains(QStringLiteral("enroll-completed")))
            {
                finished = true;
                progress->setValue(progress->maximum());
                instructions->setText(QStringLiteral("Fingerprint added successfully!"));
                startBtn->setEnabled(false);
                cancelBtn->setText(QStringLiteral("Done"));
            }
            else if (line.contains(QStringLiteral("enroll-failed")) ||
                     line.contains(QStringLiteral("enroll-disconnected")))
            {
                instructions->setText(QStringLiteral("Enrollment failed. Click Start to try again."));
                startBtn->setEnabled(true);
                combo->setEnabled(true);
            }
        }
    };

    connect(enrollProc, &QProcess::readyReadStandardOutput, &dlg, handleOutput);
    connect(enrollProc, &QProcess::readyReadStandardError, &dlg, handleOutput);
    connect(enrollProc, &QProcess::finished, &dlg, [&](int exitCode, QProcess::ExitStatus) {
        if (!finished && exitCode == 0)
        {
            finished = true;
            progress->setValue(progress->maximum());
            instructions->setText(QStringLiteral("Fingerprint added successfully!"));
            startBtn->setEnabled(false);
            cancelBtn->setText(QStringLiteral("Done"));
        }
        else if (!finished)
        {
            startBtn->setEnabled(true);
            combo->setEnabled(true);
        }
    });

    connect(startBtn, &QPushButton::clicked, &dlg, [&]() {
        stages = 0;
        finished = false;
        progress->setRange(0, 5);
        progress->setValue(0);
        combo->setEnabled(false);
        startBtn->setEnabled(false);
        instructions->setText(QStringLiteral("Touch your %1 to the sensor now…")
                                  .arg(prettyFingerName(combo->currentData().toString()).toLower()));
        enrollProc->start(QStringLiteral("fprintd-enroll"), {QStringLiteral("-f"), combo->currentData().toString()});
    });

    connect(cancelBtn, &QPushButton::clicked, &dlg, [&]() {
        if (enrollProc->state() != QProcess::NotRunning)
        {
            enrollProc->terminate();
            enrollProc->waitForFinished(1500);
        }
        dlg.accept();
    });

    dlg.exec();
    if (enrollProc->state() != QProcess::NotRunning)
    {
        enrollProc->terminate();
        enrollProc->waitForFinished(1500);
    }
    refreshFingerprint();
}

void FingerprintPane::removeFinger(const QString& finger)
{
    const auto answer = QMessageBox::question(this, QStringLiteral("Remove Fingerprint"),
        QStringLiteral("Delete %1?").arg(prettyFingerName(finger)));
    if (answer != QMessageBox::Yes)
        return;

    QProcess proc;
    proc.start(QStringLiteral("fprintd-delete"), {fp_user, QStringLiteral("-f"), finger});
    proc.waitForFinished(10000);
    if (proc.exitCode() != 0)
    {
        const QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        QMessageBox::warning(this, QStringLiteral("Remove Fingerprint"),
            err.isEmpty() ? QStringLiteral("Could not remove fingerprint.") : err);
    }
    refreshFingerprint();
}
