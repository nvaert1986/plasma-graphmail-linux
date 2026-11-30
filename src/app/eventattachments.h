// SPDX-FileCopyrightText: 2026 plasma-graphmail-linux contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "store.h"

#include <QHash>
#include <QObject>
#include <QStringList>

#include <functional>
#include <memory>

class QTemporaryDir;
class QWidget;

namespace GraphMail
{

class AttachmentStrip;
class DaemonClient;
class MailboxSet;

// An appointment's attachments in its dialog (0.14.6): the mail's attachment strip, filled from
// Microsoft 365 when the appointment is opened (the cache only knows whether there are any).
// Open, Preview and the Save actions download the content through the daemon, as needed.
class EventAttachments : public QObject
{
    Q_OBJECT

public:
    EventAttachments(MailboxSet *mailboxes, DaemonClient *daemon, QWidget *parent);
    ~EventAttachments() override;

    AttachmentStrip *strip() const;
    // Asks for the list of this event (an account/mailbox key, the cache's event id)
    void load(const QString &mailboxKey, qint64 event);

    // Tests: the names shown, the count once the list is there (-1 failed, -2 not yet), and
    // Save All into a folder without a dialog (returns how many downloads it started)
    QStringList namesForTests() const;
    int countForTests() const;
    int saveAllForTests(const QString &folder);

Q_SIGNALS:
    // The list arrived (count shown), or could not be fetched (-1)
    void loaded(int count);
    // A save finished (tests)
    void saved(const QString &path, bool ok);

private:
    AttachmentRow row(qint64 id) const;
    QString fileName(const AttachmentRow &a) const;
    // Downloads one into path; done(ok)
    void fetch(qint64 id, const QString &path, const std::function<void(bool)> &done);
    bool refuseLink(qint64 id);
    void open(qint64 id);
    void preview(qint64 id);
    void saveTo(qint64 id, const QString &path);
    int saveAll(const QString &folder);
    QString tempPath(qint64 id);
    void problem(const QString &text);

    MailboxSet *m_mailboxes;
    DaemonClient *m_daemon;
    QWidget *m_parent;
    AttachmentStrip *m_strip;
    QString m_mailboxKey;
    qint64 m_event = 0;
    int m_count = -2;
    QList<AttachmentRow> m_rows;
    // file, item (an Outlook item: MIME) or reference (a link without content)
    QHash<qint64, QString> m_kinds;
    std::unique_ptr<QTemporaryDir> m_tempDir;
};

}
