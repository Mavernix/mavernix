#include "security-pane.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTabWidget>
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

# Strip any existing managed block and any standalone pam_fprintd.so auth line.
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
    # Avoid duplicating an existing unmanaged pam_fprintd line.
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
} // namespace

SecurityPane::SecurityPane(Choices& choices, QWidget* parent) : QWidget(parent), choices(choices)
{
    fp_user = currentUserName();
    fp_tools_available = !QStandardPaths::findExecutable(QStringLiteral("fprintd-list")).isEmpty()
        && !QStandardPaths::findExecutable(QStringLiteral("fprintd-enroll")).isEmpty()
        && !QStandardPaths::findExecutable(QStringLiteral("fprintd-delete")).isEmpty();

    auto* tabs = new QTabWidget(this);

    // --- General tab ---
    auto* gen = new QWidget;
    lock_on_sleep = new QCheckBox(QStringLiteral("Require password after sleep or screen saver begins"));
    lock_delay = new QComboBox;
    lock_delay->addItem(QStringLiteral("Immediately"), 0);
    lock_delay->addItem(QStringLiteral("5 seconds"), 5);
    lock_delay->addItem(QStringLiteral("1 minute"), 60);
    lock_delay->addItem(QStringLiteral("5 minutes"), 300);

    loading = true;
    const QVariant lockVal = choices.value(QStringLiteral("energy"), QStringLiteral("lock_on_sleep"));
    lock_on_sleep->setChecked(lockVal.isValid() ? lockVal.toBool() : true);
    const int delayVal = choices.value(QStringLiteral("energy"), QStringLiteral("lock_delay_s")).toInt();
    const int dIdx = lock_delay->findData(delayVal);
    lock_delay->setCurrentIndex(dIdx >= 0 ? dIdx : 0);
    lock_delay->setEnabled(lock_on_sleep->isChecked());
    loading = false;

    connect(lock_on_sleep, &QCheckBox::toggled, this, [this](bool on) {
        lock_delay->setEnabled(on);
        if (!loading)
            this->choices.set(QStringLiteral("energy"), QStringLiteral("lock_on_sleep"), on);
    });
    connect(lock_delay, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (!loading && idx >= 0)
            this->choices.set(QStringLiteral("energy"), QStringLiteral("lock_delay_s"), lock_delay->itemData(idx).toInt());
    });

    auto* lock_now = new QPushButton(QStringLiteral("Lock Screen Now"));
    lock_now->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(lock_now, &QPushButton::clicked, this, []() {
        QProcess::startDetached(QStringLiteral("loginctl"), {QStringLiteral("lock-session")});
    });

    auto* gen_form = new QFormLayout(gen);
    gen_form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    gen_form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    gen_form->setVerticalSpacing(14);
    gen_form->addRow(QString(), lock_on_sleep);
    gen_form->addRow(QStringLiteral("Delay:"), lock_delay);
    gen_form->addRow(QString(), lock_now);
    tabs->addTab(gen, QStringLiteral("General"));

    // --- Fingerprint / Fingerprint tab ---
    auto* fp = new QWidget;
    auto* fp_layout = new QVBoxLayout(fp);
    fp_layout->setContentsMargins(20, 16, 20, 16);
    fp_layout->setSpacing(12);

    fp_status = new QLabel(QStringLiteral("Checking fingerprint sensor…"));
    fp_status->setWordWrap(true);
    fp_layout->addWidget(fp_status);

    auto* fp_group = new QGroupBox(QStringLiteral("Enrolled Fingerprints")
                                             );
    auto* fp_group_layout = new QVBoxLayout(fp_group);
    fp_list = new QListWidget;
    fp_list->setMinimumHeight(96);
    fp_list->setSelectionMode(QAbstractItemView::SingleSelection);
    fp_group_layout->addWidget(fp_list);

    auto* fp_btn_row = new QHBoxLayout;
    fp_add = new QPushButton(QStringLiteral("Add a Fingerprint…"));
    fp_remove = new QPushButton(QStringLiteral("Remove Selected"));
    fp_remove_all = new QPushButton(QStringLiteral("Remove All"));
    fp_remove->setEnabled(false);
    fp_remove_all->setEnabled(false);
    fp_btn_row->addWidget(fp_add);
    fp_btn_row->addWidget(fp_remove);
    fp_btn_row->addWidget(fp_remove_all);
    fp_btn_row->addStretch(1);
    fp_group_layout->addLayout(fp_btn_row);
    fp_layout->addWidget(fp_group);

    connect(fp_list, &QListWidget::currentRowChanged, this, [this](int row) {
        fp_remove->setEnabled(fp_device_ready && row >= 0);
    });
    connect(fp_add, &QPushButton::clicked, this, &SecurityPane::openEnrollDialog);
    connect(fp_remove, &QPushButton::clicked, this, &SecurityPane::removeSelectedFinger);
    connect(fp_remove_all, &QPushButton::clicked, this, &SecurityPane::removeAllFingers);

    auto* pam_group = new QGroupBox(QStringLiteral("Use Fingerprint For:")
                                              );
    auto* pam_layout = new QVBoxLayout(pam_group);
    pam_layout->setSpacing(8);

    fp_lock_screen = new QCheckBox(QStringLiteral("Unlocking the lock screen"));
    loading = true;
    const QVariant lockTouchVal = choices.value(QStringLiteral("lock"), QStringLiteral("fingerprint_unlock"));
    fp_lock_screen->setChecked(lockTouchVal.isValid() ? lockTouchVal.toBool() : true);
    loading = false;
    connect(fp_lock_screen, &QCheckBox::toggled, this, [this](bool on) {
        if (!loading)
            this->choices.set(QStringLiteral("lock"), QStringLiteral("fingerprint_unlock"), on);
    });

    fp_pam_sddm = new QCheckBox(QStringLiteral("Unlocking at login screen (SDDM)"));
    fp_pam_sudo = new QCheckBox(QStringLiteral("Administrator commands in Terminal (sudo)"));
    fp_pam_polkit = new QCheckBox(QStringLiteral("System authentication prompts (Polkit)"));

    pam_layout->addWidget(fp_lock_screen);
    pam_layout->addWidget(with_note(
        fp_pam_sddm,
        QStringLiteral("On SDDM, type your password normally, or press Enter with a blank password to use your finger.")));
    pam_layout->addWidget(fp_pam_sudo);
    pam_layout->addWidget(fp_pam_polkit);

    fp_pam_note = new QLabel;
    fp_pam_note->setWordWrap(true);
    fp_pam_note->setFont(scaled_font(fp_pam_note->font(), small_words_scale));
    fp_pam_note->setVisible(false);
    pam_layout->addWidget(fp_pam_note);
    fp_layout->addWidget(pam_group);
    fp_layout->addStretch(1);

    connect(fp_pam_sddm, &QCheckBox::toggled, this, [this](bool on) {
        if (!loading)
            setPamServiceEnabled(QStringLiteral("sddm"), on);
    });
    connect(fp_pam_sudo, &QCheckBox::toggled, this, [this](bool on) {
        if (!loading)
            setPamServiceEnabled(QStringLiteral("sudo"), on);
    });
    connect(fp_pam_polkit, &QCheckBox::toggled, this, [this](bool on) {
        if (!loading)
            setPamServiceEnabled(QStringLiteral("polkit-1"), on);
    });

    tabs->addTab(fp, QStringLiteral("Fingerprint"));

    // --- Firewall tab ---
    auto* fw = new QWidget;
    fw_status = new QLabel;
    fw_toggle = new QPushButton;
    fw_toggle->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(fw_toggle, &QPushButton::clicked, this, [this]() {
        if (fw_backend.isEmpty() || QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty())
            return;
        QStringList args;
        if (fw_backend == QLatin1String("ufw"))
            args = {QStringLiteral("ufw"), fw_active ? QStringLiteral("disable") : QStringLiteral("enable")};
        else
            args = {QStringLiteral("systemctl"), fw_active ? QStringLiteral("stop") : QStringLiteral("start"), QStringLiteral("firewalld")};
        QProcess proc;
        proc.start(QStringLiteral("pkexec"), args);
        proc.waitForFinished(30000);
        refreshFirewall();
    });

    auto* fw_form = new QFormLayout(fw);
    fw_form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    fw_form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    fw_form->setVerticalSpacing(14);
    fw_form->addRow(QStringLiteral("Firewall:"), fw_status);
    fw_form->addRow(QString(), fw_toggle);
    tabs->addTab(fw, QStringLiteral("Firewall"));

    // --- Privacy tab ---
    auto* priv = new QWidget;
    auto* priv_note = new QLabel(QStringLiteral("Manage desktop history and recent items."));
    priv_note->setWordWrap(true);
    auto* clear_recent = new QPushButton(QStringLiteral("Clear Recent Items"));
    clear_recent->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(clear_recent, &QPushButton::clicked, this, [this]() {
        this->choices.set(QStringLiteral("panel"), QStringLiteral("recent_items"), QStringList());
        QMessageBox::information(this, QStringLiteral("Privacy"), QStringLiteral("Recent items cleared."));
    });
    auto* priv_form = new QFormLayout(priv);
    priv_form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    priv_form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    priv_form->setVerticalSpacing(14);
    priv_form->addRow(QString(), priv_note);
    priv_form->addRow(QString(), clear_recent);
    tabs->addTab(priv, QStringLiteral("Privacy"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(tabs);

    refreshFirewall();
    refreshFingerprint();
    refreshPamState();
}

void SecurityPane::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refreshFirewall();
    refreshFingerprint();
    refreshPamState();
}

void SecurityPane::refreshFirewall()
{
    if (!QStandardPaths::findExecutable(QStringLiteral("ufw")).isEmpty())
    {
        fw_backend = QStringLiteral("ufw");
        QProcess p;
        p.start(QStringLiteral("systemctl"), {QStringLiteral("is-active"), QStringLiteral("ufw")});
        p.waitForFinished(2000);
        fw_active = (p.exitCode() == 0);
    }
    else if (!QStandardPaths::findExecutable(QStringLiteral("firewall-cmd")).isEmpty())
    {
        fw_backend = QStringLiteral("firewalld");
        QProcess p;
        p.start(QStringLiteral("systemctl"), {QStringLiteral("is-active"), QStringLiteral("firewalld")});
        p.waitForFinished(2000);
        fw_active = (p.exitCode() == 0);
    }
    else
    {
        fw_backend.clear();
        fw_active = false;
    }

    if (fw_backend.isEmpty())
    {
        fw_status->setText(QStringLiteral("No supported firewall (ufw or firewalld) installed."));
        fw_toggle->setVisible(false);
    }
    else
    {
        fw_status->setText(fw_active ? QStringLiteral("On (%1)").arg(fw_backend) : QStringLiteral("Off (%1)").arg(fw_backend));
        fw_toggle->setText(fw_active ? QStringLiteral("Turn Off Firewall") : QStringLiteral("Turn On Firewall"));
        fw_toggle->setVisible(true);
    }
}

QString SecurityPane::prettyFingerName(const QString& id)
{
    QStringList parts = id.split(QLatin1Char('-'), Qt::SkipEmptyParts);
    for (QString& part : parts)
    {
        if (!part.isEmpty())
            part[0] = part[0].toUpper();
    }
    return parts.join(QLatin1Char(' '));
}

bool SecurityPane::pamFileHasFprintd(const QString& path)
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

void SecurityPane::refreshPamState()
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
    const QVariant lockTouchVal = choices.current(QStringLiteral("lock"), QStringLiteral("touch_id"));
    fp_lock_screen->setChecked(lockTouchVal.isValid() ? lockTouchVal.toBool() : true);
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
        fp_pam_note->setText(QStringLiteral("Changes back up each PAM file to *.mavernix-bak before editing."));
        fp_pam_note->setVisible(true);
    }
}

void SecurityPane::setPamServiceEnabled(const QString& service, bool enable)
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
            QMessageBox::warning(this, QStringLiteral("Fingerprint Setup"),
                                 QStringLiteral("Could not update /etc/pam.d/%1:\n%2").arg(service, err));
    }
    refreshPamState();
}

void SecurityPane::refreshFingerprint()
{
    if (!fp_tools_available)
    {
        fp_device_ready = false;
        fp_enrolled.clear();
        fp_list->clear();
        fp_add->setEnabled(false);
        fp_remove->setEnabled(false);
        fp_remove_all->setEnabled(false);
        fp_status->setText(QStringLiteral("Fingerprint support requires the fprintd package."));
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

            QString deviceName;
            static const QRegularExpression devRe(QStringLiteral("Fingerprints for user .+ on (.+):"));
            const auto devMatch = devRe.match(combined);
            if (devMatch.hasMatch())
                deviceName = devMatch.captured(1).trimmed();

            QStringList fingers;
            static const QRegularExpression fingerRe(QStringLiteral("^\\s*-\\s*(?:#\\d+:\\s*)?([a-z]+-[a-z-]+)\\s*$"));
            for (const QString& line : combined.split(QLatin1Char('\n')))
            {
                const auto m = fingerRe.match(line);
                if (m.hasMatch())
                    fingers.append(m.captured(1));
            }

            const bool noDevice = exitCode != 0
                || combined.contains(QStringLiteral("No devices available"), Qt::CaseInsensitive);
            fp_device_ready = !noDevice;
            fp_enrolled = fingers;

            fp_list->clear();
            for (const QString& f : fingers)
            {
                auto* item = new QListWidgetItem(prettyFingerName(f));
                item->setData(Qt::UserRole, f);
                fp_list->addItem(item);
            }

            if (noDevice)
            {
                fp_status->setText(QStringLiteral("No fingerprint reader detected."));
            }
            else if (!deviceName.isEmpty())
            {
                fp_status->setText(QStringLiteral("Sensor: %1 (%2 enrolled)")
                                       .arg(deviceName)
                                       .arg(fingers.size()));
            }
            else
            {
                fp_status->setText(QStringLiteral("Fingerprint sensor ready (%1 enrolled).").arg(fingers.size()));
            }

            fp_add->setEnabled(fp_device_ready);
            fp_remove->setEnabled(fp_device_ready && fp_list->currentRow() >= 0);
            fp_remove_all->setEnabled(fp_device_ready && !fingers.isEmpty());
        });
    }

    fp_list_proc->start(QStringLiteral("fprintd-list"), {fp_user});
}

void SecurityPane::openEnrollDialog()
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

    auto* instructions = new QLabel(QStringLiteral("Choose a finger and click Start, then lift and rest your finger repeatedly on the sensor."));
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
            else if (line.contains(QStringLiteral("enroll-failed")) || line.contains(QStringLiteral("enroll-disconnected")))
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
        instructions->setText(QStringLiteral("Touch your %1 to the sensor now…").arg(prettyFingerName(combo->currentData().toString()).toLower()));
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

void SecurityPane::removeSelectedFinger()
{
    auto* item = fp_list->currentItem();
    if (item == nullptr)
        return;
    const QString finger = item->data(Qt::UserRole).toString();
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

void SecurityPane::removeAllFingers()
{
    if (fp_enrolled.isEmpty())
        return;
    const auto answer = QMessageBox::question(
        this,
        QStringLiteral("Remove All Fingerprints"),
        QStringLiteral("Delete all enrolled fingerprints for %1?").arg(fp_user));
    if (answer != QMessageBox::Yes)
        return;

    QProcess proc;
    proc.start(QStringLiteral("fprintd-delete"), {fp_user});
    proc.waitForFinished(10000);
    if (proc.exitCode() != 0)
    {
        const QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        QMessageBox::warning(this, QStringLiteral("Remove All Fingerprints"),
                             err.isEmpty() ? QStringLiteral("Could not remove fingerprints.") : err);
    }
    refreshFingerprint();
}
