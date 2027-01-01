#include "overview.hpp"

#include <QAbstractButton>
#include <QColor>
#include <QFile>
#include <QIcon>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionFocusRect>

static QColor parse_color(const QString& text)
{
    // Theme files write #rrggbbaa (CSS order); QColor(QString) reads 8-digit hex as #aarrggbb.
    if (text.size() == 9 && text.startsWith(QLatin1Char('#')))
    {
        bool ok = false;
        const uint value = text.mid(1).toUInt(&ok, 16);
        if (ok)
        {
            return QColor((value >> 24) & 0xff, (value >> 16) & 0xff, (value >> 8) & 0xff, value & 0xff);
        }
    }
    return QColor(text);
}

static int number(const QVariantMap& looks, const char* key, int otherwise)
{
    return looks.value(QLatin1String(key), otherwise).toInt();
}

static QColor color(const QVariantMap& looks, const char* key, const char* otherwise)
{
    return parse_color(looks.value(QLatin1String(key), QLatin1String(otherwise)).toString());
}

// Opacity of a pane's button that does not match the search.
static const double paled_opacity = 0.3;
// Opacity of black over a pressed icon.
static const double pressed_darkening = 0.35;

struct CellLooks
{
    int icon_size;
    int icon_top;
    int label_baseline;
    int label_line_pitch;
    QColor label_color;
};

// One pane's button. Drawn here rather than as a tool button, whose style
// pads and centres as it likes: the theme says where icon and words lie.
class OverviewCell : public QAbstractButton
{
  public:
    OverviewCell(const QIcon& icon, const QStringList& lines, const CellLooks& looks, QWidget* parent)
        : QAbstractButton(parent), lines(lines), looks(looks)
    {
        setIcon(icon);
        setFocusPolicy(Qt::TabFocus);
    }

    void setStrength(double strength)
    {
        this->strength = strength;
        update();
    }

  protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setOpacity(strength);

        const int icon_left = (width() - looks.icon_size) / 2;
        // Icon themes seldom have the exact size, and an enlarged smaller
        // one is blurred: take twice the size and scale down.
        const int taken_size = looks.icon_size * 2;
        QPixmap picture = icon().pixmap(QSize(taken_size, taken_size), devicePixelRatioF());
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        if (isDown())
        {
            // Darkened only where the icon is, not its whole square.
            QPainter darkener(&picture);
            darkener.setCompositionMode(QPainter::CompositionMode_SourceAtop);
            darkener.fillRect(picture.rect(), QColor(0, 0, 0, int(pressed_darkening * 255)));
        }
        painter.drawPixmap(QRect(icon_left, looks.icon_top, looks.icon_size, looks.icon_size), picture);

        painter.setPen(looks.label_color);
        for (int line = 0; line < lines.size(); line++)
        {
            const int text_width = fontMetrics().horizontalAdvance(lines[line]);
            painter.drawText(
                (width() - text_width) / 2, looks.label_baseline + line * looks.label_line_pitch, lines[line]);
        }

        if (hasFocus())
        {
            QStyleOptionFocusRect ring;
            ring.initFrom(this);
            style()->drawPrimitive(QStyle::PE_FrameFocusRect, &ring, &painter, this);
        }
    }

  private:
    QStringList lines;
    CellLooks looks;
    double strength = 1.0;
};

// As the config breaks it, else one line, or two broken at the space
// nearest the middle if it is wider than its cell.
static QStringList in_lines(const QString& title, const QFontMetrics& metrics, int widest)
{
    if (title.contains(QLatin1Char('\n')))
    {
        return title.split(QLatin1Char('\n'));
    }
    if (metrics.horizontalAdvance(title) <= widest)
    {
        return {title};
    }
    int best = -1;
    for (int at = title.indexOf(QLatin1Char(' ')); at >= 0; at = title.indexOf(QLatin1Char(' '), at + 1))
    {
        if (best < 0 || qAbs(at - title.size() / 2) < qAbs(best - title.size() / 2))
        {
            best = at;
        }
    }
    if (best < 0)
    {
        return {title};
    }
    return {title.left(best), title.mid(best + 1)};
}

Overview::Overview(const QList<QList<Entry>>& groups, const QVariantMap& looks, QWidget* parent)
    : QWidget(parent), looks(looks)
{
    const int columns = number(looks, "columns", 6);
    const int cell_pitch = number(looks, "cell_pitch", 110);
    const int first_cell_middle = number(looks, "first_cell_middle", 65);
    const int line_pitch = number(looks, "line_pitch", 104);
    const int group_bottom = number(looks, "group_bottom", 12);
    // A line between two stripes, and a lighter one under it.
    const int lines_between = 2;

    CellLooks cell;
    cell.icon_size = number(looks, "icon_size", 48);
    cell.icon_top = number(looks, "icon_top", 14);
    cell.label_baseline = number(looks, "label_baseline", 82);
    cell.label_line_pitch = number(looks, "label_line_pitch", 15);
    cell.label_color = color(looks, "label_color", "#202020");

    total_width = first_cell_middle + (columns - 1) * cell_pitch + first_cell_middle;

    QFont label_font = font();
    label_font.setPixelSize(number(looks, "label_font_size", 12));
    // A little wider than the pitch, as two neighbours seldom both are.
    const int widest_label = cell_pitch - 4;

    int top = 0;
    for (const QList<Entry>& group : groups)
    {
        if (group.isEmpty())
        {
            continue;
        }
        const int lines = (int(group.size()) + columns - 1) / columns;
        const int height = lines * line_pitch + group_bottom;
        stripes.append({top, height});

        const bool dark = palette().window().color().lightness() < 128;
        for (int place = 0; place < group.size(); place++)
        {
            const Entry& entry = group[place];
            QIcon icon = entry.icon.startsWith(QLatin1Char('/')) && QFile::exists(entry.icon)
                             ? QIcon(entry.icon)
                             : QIcon::fromTheme(entry.icon);
            if (entry.name == QLatin1String("fingerprint") && (icon.isNull() || entry.icon.startsWith(QLatin1Char('/'))))
            {
                QPixmap pm(96, 96);
                pm.fill(Qt::transparent);
                QPainter p(&pm);
                p.setRenderHint(QPainter::Antialiasing, true);
                p.setRenderHint(QPainter::SmoothPixmapTransform, true);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(0, 0, 0, 32));
                p.drawEllipse(QRectF(6, 7, 84, 84));
                p.setBrush(QColor(246, 246, 248));
                p.setPen(QPen(QColor(0, 0, 0, 38), 1.5));
                p.drawEllipse(QRectF(6, 5, 84, 84));
                if (!icon.isNull())
                {
                    p.drawPixmap(QRect(16, 15, 64, 64), icon.pixmap(QSize(64, 64)));
                }
                else
                {
                    QPen fp(QColor(235, 38, 92), 3.0, Qt::SolidLine, Qt::RoundCap);
                    p.setPen(fp);
                    p.setBrush(Qt::NoBrush);
                    const QPointF c(48, 50);
                    for (int r = 10; r <= 30; r += 6)
                    {
                        p.drawArc(QRectF(c.x() - r * 0.85, c.y() - r, r * 1.7, r * 2.0), -50 * 16, 260 * 16);
                    }
                    p.drawLine(QPointF(c.x(), c.y() - 4), QPointF(c.x(), c.y() + 14));
                }
                icon = QIcon(pm);
            }
            if (icon.isNull())
            {
                icon = QIcon::fromTheme(QStringLiteral("preferences-system"));
            }
            if (dark && (entry.name == QLatin1String("users") || entry.name == QLatin1String("startup")))
            {
                QIcon lightened;
                for (const int sz : {32, 64, 128})
                {
                    QPixmap pm = icon.pixmap(sz, sz);
                    if (!pm.isNull())
                    {
                        QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
                        for (int y = 0; y < img.height(); ++y)
                        {
                            QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
                            for (int x = 0; x < img.width(); ++x)
                            {
                                const int a = qAlpha(row[x]);
                                if (a > 0)
                                {
                                    // Lift dark silhouettes to light grey #9c9c9c while keeping alpha.
                                    const int r = qRed(row[x]) * 255 / a;
                                    const int g = qGreen(row[x]) * 255 / a;
                                    const int b = qBlue(row[x]) * 255 / a;
                                    if (r < 90 && g < 90 && b < 90)
                                    {
                                        const int nr = (156 * a) / 255;
                                        row[x] = qRgba(nr, nr, nr, a);
                                    }
                                }
                            }
                        }
                        lightened.addPixmap(QPixmap::fromImage(img));
                    }
                }
                if (!lightened.isNull())
                {
                    icon = lightened;
                }
            }
            auto* button =
                new OverviewCell(icon, in_lines(entry.title, QFontMetrics(label_font), widest_label), cell, this);
            button->setFont(label_font);
            button->setAccessibleName(QString(entry.title).replace(QLatin1Char('\n'), QLatin1Char(' ')));
            // A cell reaches into the room under its line, for a name's second line.
            button->setGeometry(first_cell_middle - cell_pitch / 2 + (place % columns) * cell_pitch,
                top + (place / columns) * line_pitch, cell_pitch, line_pitch + group_bottom);
            connect(button, &QAbstractButton::clicked, this, [this, name = entry.name]() { emit chosen(name); });
            buttons.append({button, entry.name, QString(entry.title).replace(QLatin1Char('\n'), QLatin1Char(' ')),
                entry.keywords});
        }
        top += height + lines_between;
    }
    total_height = top - lines_between;
}

QSize Overview::sizeHint() const
{
    return QSize(total_width, total_height);
}

void Overview::mark(const QString& text)
{
    for (const Button& entry : buttons)
    {
        const bool paled = !text.isEmpty() && !entry.matches(text);
        entry.button->setStrength(paled ? paled_opacity : 1.0);
    }
}

QString Overview::firstWith(const QString& text) const
{
    for (const Button& entry : buttons)
    {
        if (entry.matches(text))
        {
            return entry.name;
        }
    }
    return QString();
}

void Overview::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const QColor shades[] = {color(looks, "stripe", "#f4f4f4"), color(looks, "stripe_alternate", "#ebebeb")};
    // The lines under a stripe have their own colours for each shade.
    const QStringList lines = looks.value(QStringLiteral("line_colors")).toStringList();
    const QStringList light_lines = looks.value(QStringLiteral("light_line_colors")).toStringList();
    const auto line_color = [](const QStringList& colors, int index, const char* otherwise) {
        return colors.isEmpty() ? QColor(QLatin1String(otherwise)) : parse_color(colors[index % colors.size()]);
    };

    for (int index = 0; index < stripes.size(); index++)
    {
        const Stripe& stripe = stripes[index];
        painter.fillRect(0, stripe.top, width(), stripe.height, shades[index % 2]);
        painter.fillRect(0, stripe.top + stripe.height, width(), 1, line_color(lines, index, "#d0d0d0"));
        painter.fillRect(0, stripe.top + stripe.height + 1, width(), 1, line_color(light_lines, index, "#f8f8f8"));
    }
    // Below the last stripe the first shade goes on to the window's end.
    if (!stripes.isEmpty())
    {
        const int below = stripes.last().top + stripes.last().height + 2;
        painter.fillRect(0, below, width(), height() - below, shades[stripes.size() % 2]);
    }
}
