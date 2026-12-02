// SPDX-FileCopyrightText: 2026 plasma-graphmail-linux contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "outgoing.h"

#include <QLabel>

namespace GraphMail
{

// The To and Cc lines of the reading pane, as Outlook shows them (0.14.8): collapsed, one line each
// with the names that fit and "+ 35 more" (the address on hover); expanded, everyone as
// "Name <address>" with "Show less". A mail to many people no longer pushes its text far down.
class RecipientsLabel : public QLabel
{
    Q_OBJECT

public:
    explicit RecipientsLabel(QWidget *parent = nullptr);

    // The cache's lists ("Name <address>; ..."); shown collapsed
    void setRecipients(const QString &to, const QString &cc);
    bool isExpanded() const;
    void setExpanded(bool expanded);
    // How many recipients the collapsed lines leave out (0: everything fits, no link)
    int hiddenCount() const;

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void render();
    // One collapsed line: the names that fit in `width`, then the "more" link; hidden counts the rest
    QString collapsedLine(const QString &label, const QList<OutgoingRecipient> &list, const QString &kind, int width, int *hidden) const;
    QString expandedLine(const QString &label, const QList<OutgoingRecipient> &list) const;
    QString moreText(int count) const;

    QList<OutgoingRecipient> m_to;
    QList<OutgoingRecipient> m_cc;
    bool m_expanded = false;
    int m_hidden = 0;
    int m_renderedWidth = -1;
};

}
