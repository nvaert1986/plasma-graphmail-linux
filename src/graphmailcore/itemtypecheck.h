// SPDX-FileCopyrightText: 2026 plasma-graphmail-linux contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "collectionsync.h"

#include <QObject>
#include <QSet>

#include <functional>

namespace GraphMail
{

// Microsoft 365's kind of every cached message read again (0.14.6): normal mail, meeting request,
// meeting response or update. The cache keeps the kind it saw when the message first arrived and
// the folder delta does not report a later change of it, so an invitation could stay a normal mail
// (no meeting bar); messages cached before the kind was stored (2026-11-11) all were. One paged
// listing of the mailbox's messages with only their ids: Graph adds @odata.type to each one that
// is not a plain message.
class ItemTypeCheck : public QObject
{
    Q_OBJECT

public:
    struct Result {
        bool ok = false;
        bool networkError = false;
        QString error;
        int checked = 0;
        int corrected = 0;
        // The folders of the corrected messages
        QSet<qint64> folders;
    };

    explicit ItemTypeCheck(SyncContext *ctx, QObject *parent = nullptr);

    // since 0: every message of the mailbox; otherwise those received from then on (ms). done is
    // called once.
    void run(qint64 since, const std::function<void(const Result &)> &done);

    static constexpr int pageSize = 1000;

private:
    void page(const QString &url);
    void finish();

    SyncContext *m_ctx;
    std::function<void(const Result &)> m_done;
    Result m_result;
};

}
