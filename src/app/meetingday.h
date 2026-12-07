// SPDX-FileCopyrightText: 2026 plasma-graphmail-linux contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "calendardata.h"

#include <QWidget>

namespace GraphMail
{

class MailboxSet;
class TimeGridView;

// Under an invitation's meeting bar, as Outlook shows it (0.14.9): the user's own calendar on the
// meeting's day around its time, the meeting highlighted, from the cache (no Graph requests)
class MeetingDay : public QWidget
{
    Q_OBJECT

public:
    explicit MeetingDay(QWidget *parent = nullptr);

    void setMailboxes(MailboxSet *mailboxes);
    // The mailbox's own calendars on the meeting's day; the meeting (its graph id, or these times
    // and subject when the calendar does not have it yet) highlighted. Gives the subjects of the
    // appointments it overlaps.
    QStringList show(const QString &mailboxKey, const QString &eventGraphId, const QDateTime &start, const QDateTime &end, bool allDay, const QString &subject);

    // The appointments the meeting overlaps: busy, tentative, away or elsewhere (not free), not
    // cancelled, not the meeting itself (or an occurrence of it); all-day ones only when busy or away
    static QStringList overlaps(const QList<DisplayEvent> &events, const QString &eventGraphId, const QDateTime &start, const QDateTime &end, bool allDay);

    // Tests
    int eventCountForTests() const;

Q_SIGNALS:
    // A click on an appointment, or elsewhere in the day
    void eventOpenRequested(const QString &mailboxKey, qint64 event);
    void dayOpenRequested(QDate day);

private:
    MailboxSet *m_mailboxes = nullptr;
    CalendarData *m_data = nullptr;
    TimeGridView *m_view;
    QDate m_day;
    int m_count = 0;
};

}
