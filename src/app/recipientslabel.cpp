// SPDX-FileCopyrightText: 2026 plasma-graphmail-linux contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "recipientslabel.h"

#include <KLocalizedString>

#include <QCursor>
#include <QFontMetrics>
#include <QResizeEvent>
#include <QToolTip>

namespace GraphMail
{

namespace
{
QString shownName(const OutgoingRecipient &r)
{
    return r.name.isEmpty() ? r.address : r.name;
}
}

RecipientsLabel::RecipientsLabel(QWidget *parent)
    : QLabel(parent)
{
    setTextFormat(Qt::RichText);
    setWordWrap(true);
    setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
    // A name's address on hover, as Outlook's contact card would show it
    connect(this, &QLabel::linkHovered, this, [this](const QString &link) {
        const QStringList parts = link.split(QLatin1Char(':'));
        if (parts.size() == 3 && parts.at(0) == QLatin1String("r")) {
            const QList<OutgoingRecipient> &list = parts.at(1) == QLatin1String("cc") ? m_cc : m_to;
            const int index = parts.at(2).toInt();
            if (index >= 0 && index < list.size()) {
                QToolTip::showText(QCursor::pos(), list.at(index).address, this);
                return;
            }
        }
        QToolTip::hideText();
    });
    connect(this, &QLabel::linkActivated, this, [this](const QString &link) {
        if (link == QLatin1String("more")) {
            setExpanded(true);
        } else if (link == QLatin1String("less")) {
            setExpanded(false);
        }
    });
}

void RecipientsLabel::setRecipients(const QString &to, const QString &cc)
{
    m_to = parseRecipients(to);
    m_cc = parseRecipients(cc);
    m_expanded = false;
    render();
}

bool RecipientsLabel::isExpanded() const
{
    return m_expanded;
}

void RecipientsLabel::setExpanded(bool expanded)
{
    m_expanded = expanded;
    render();
}

int RecipientsLabel::hiddenCount() const
{
    return m_hidden;
}

void RecipientsLabel::resizeEvent(QResizeEvent *event)
{
    QLabel::resizeEvent(event);
    // The collapsed lines hold as many names as the width allows
    if (!m_expanded && event->size().width() != m_renderedWidth) {
        render();
    }
}

QString RecipientsLabel::moreText(int count) const
{
    return i18ncp("@action:button recipients left out", "+ %1 more", "+ %1 more", count);
}

QString RecipientsLabel::collapsedLine(const QString &label, const QList<OutgoingRecipient> &list, const QString &kind, int width, int *hidden) const
{
    const QFontMetrics metrics(font());
    const QString separator = QStringLiteral("; ");
    // A little room to spare: the line must never wrap
    const int available = width - metrics.horizontalAdvance(label) - 8;
    const QString linkStyle = QStringLiteral("color:%1; text-decoration:none").arg(palette().color(foregroundRole()).name());
    QStringList parts;
    int used = 0;
    int shown = 0;
    for (qsizetype i = 0; i < list.size(); ++i) {
        const QString name = shownName(list.at(i));
        const int left = int(list.size() - i - 1);
        const int add = metrics.horizontalAdvance((shown > 0 ? separator : QString()) + name);
        const int more = left > 0 ? metrics.horizontalAdvance(QStringLiteral("  ") + moreText(left)) : 0;
        if (shown > 0 && used + add + more > available) {
            break;
        }
        // The first name always shows, shortened when even that does not fit
        const QString text = shown == 0 && add + more > available ? metrics.elidedText(name, Qt::ElideRight, std::max(40, available - more)) : name;
        parts.append(QStringLiteral("<a href=\"r:%1:%2\" style=\"%3\">%4</a>").arg(kind).arg(i).arg(linkStyle, text.toHtmlEscaped()));
        used += add;
        ++shown;
    }
    *hidden = int(list.size()) - shown;
    QString line = label.toHtmlEscaped() + parts.join(separator);
    if (*hidden > 0) {
        line += QStringLiteral("&nbsp;&nbsp;<a href=\"more\">%1</a>").arg(moreText(*hidden).toHtmlEscaped());
    }
    return line;
}

QString RecipientsLabel::expandedLine(const QString &label, const QList<OutgoingRecipient> &list) const
{
    QStringList parts;
    for (const OutgoingRecipient &r : list) {
        parts.append(formatRecipient(r).toHtmlEscaped());
    }
    return label.toHtmlEscaped() + parts.join(QStringLiteral("; "));
}

void RecipientsLabel::render()
{
    // The labels without "%1": the same translated text as before ("To: %1")
    const QString toLabel = i18nc("@info message recipients", "To: %1", QString());
    const QString ccLabel = i18nc("@info message copy recipients", "Cc: %1", QString());
    m_renderedWidth = width();
    int hiddenTo = 0;
    int hiddenCc = 0;
    const QString collapsedTo = collapsedLine(toLabel, m_to, QStringLiteral("to"), width(), &hiddenTo);
    const QString collapsedCc = m_cc.isEmpty() ? QString() : collapsedLine(ccLabel, m_cc, QStringLiteral("cc"), width(), &hiddenCc);
    m_hidden = hiddenTo + hiddenCc;
    QStringList lines;
    if (m_expanded && m_hidden > 0) {
        lines.append(expandedLine(toLabel, m_to));
        if (!m_cc.isEmpty()) {
            lines.append(expandedLine(ccLabel, m_cc));
        }
        lines.last() += QStringLiteral("&nbsp;&nbsp;<a href=\"less\">%1</a>").arg(i18nc("@action:button recipients", "Show less").toHtmlEscaped());
    } else {
        lines.append(collapsedTo);
        if (!collapsedCc.isEmpty()) {
            lines.append(collapsedCc);
        }
    }
    setText(lines.join(QStringLiteral("<br>")));
}

}
