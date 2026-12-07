// SPDX-FileCopyrightText: 2026 plasma-graphmail-linux contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "meetingday.h"
#include "calendarviews.h"

#include <QApplication>
#include <QTimer>
#include <QVBoxLayout>

namespace GraphMail
{

namespace
{
// About three and a half hours of the day under its header, as Outlook's slice
constexpr int stripHeight = 240;

bool isMeeting(const DisplayEvent &e, const QString &graphId)
{
    return !graphId.isEmpty() && (e.graphId == graphId || e.seriesMaster == graphId);
}
}

MeetingDay::MeetingDay(QWidget *parent)
    : QWidget(parent)
    , m_view(new TimeGridView(this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_view);
    setFixedHeight(stripHeight);
    // A look at the day, not a place to change it: nothing is dragged or made here
    m_view->setMovable([](const DisplayEvent &) {
        return false;
    });
    connect(m_view, &CalendarView::eventActivated, this, [this](const DisplayEvent &e) {
        if (e.id != 0) {
            Q_EMIT eventOpenRequested(e.mailboxKey, e.id);
        } else {
            Q_EMIT dayOpenRequested(m_day);
        }
    });
    connect(m_view, &CalendarView::newEventRequested, this, [this] {
        Q_EMIT dayOpenRequested(m_day);
    });
    connect(m_view, &CalendarView::dayActivated, this, [this] {
        Q_EMIT dayOpenRequested(m_day);
    });
}

void MeetingDay::setMailboxes(MailboxSet *mailboxes)
{
    m_mailboxes = mailboxes;
}

QStringList MeetingDay::overlaps(const QList<DisplayEvent> &events, const QString &eventGraphId, const QDateTime &start, const QDateTime &end, bool allDay)
{
    QStringList subjects;
    for (const DisplayEvent &e : events) {
        if (isMeeting(e, eventGraphId) || e.cancelled || e.showAs == 0) {
            continue;
        }
        bool overlap = false;
        if (e.allDay) {
            // A day off or a busy day, not a reminder-like all-day item
            overlap = (e.showAs == 2 || e.showAs == 3) && e.firstDay <= (allDay ? end.date().addDays(-1) : end.date()) && e.lastDay >= start.date();
        } else {
            overlap = e.start < end && e.end > start;
        }
        if (overlap && !subjects.contains(e.subject)) {
            subjects.append(e.subject);
        }
    }
    return subjects;
}

QStringList MeetingDay::show(const QString &mailboxKey, const QString &eventGraphId, const QDateTime &start, const QDateTime &end, bool allDay, const QString &subject)
{
    if (!m_mailboxes) {
        return {};
    }
    if (!m_data) {
        m_data = new CalendarData(m_mailboxes, this);
    } else {
        m_data->reload();
    }
    m_day = start.date();
    // The mailbox's own calendars: its default one and those of the same owner
    const QStringList own = m_data->ownAddresses();
    QList<DisplayEvent> events;
    for (const CalendarInfo &c : m_data->calendars()) {
        if (c.mailboxKey != mailboxKey || !(c.isDefault || own.contains(c.owner, Qt::CaseInsensitive))) {
            continue;
        }
        events += m_data->eventsOf(mailboxKey, c.id, m_day, m_day);
    }
    // The meeting stands out; Exchange puts an invitation in the calendar on arrival, otherwise it
    // is drawn from the invitation itself
    const QColor highlight = QApplication::palette().color(QPalette::Highlight);
    bool found = false;
    for (DisplayEvent &e : events) {
        if (isMeeting(e, eventGraphId)) {
            e.color = highlight;
            found = true;
        }
    }
    if (!found) {
        DisplayEvent meeting;
        meeting.mailboxKey = mailboxKey;
        meeting.graphId = eventGraphId;
        meeting.subject = subject;
        meeting.start = start;
        meeting.end = end;
        meeting.allDay = allDay;
        meeting.firstDay = start.date();
        meeting.lastDay = allDay ? end.date().addDays(-1) : end.date();
        meeting.showAs = 1;
        meeting.color = highlight;
        events.append(meeting);
    }
    std::sort(events.begin(), events.end(), [](const DisplayEvent &a, const DisplayEvent &b) {
        return a.start < b.start;
    });
    m_count = int(events.size());
    m_view->setEvents(m_day, m_day, events);
    // An hour before the meeting at the top, once the view has its size
    const int hour = allDay ? 8 : std::max(0, start.time().hour() - 1);
    QTimer::singleShot(0, this, [this, hour] {
        m_view->scrollToHour(hour);
    });
    return overlaps(events, eventGraphId, start, end, allDay);
}

int MeetingDay::eventCountForTests() const
{
    return m_count;
}

}
