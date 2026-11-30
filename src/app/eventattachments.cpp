// SPDX-FileCopyrightText: 2026 plasma-graphmail-linux contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "eventattachments.h"
#include "attachmentpreview.h"
#include "attachmentstrip.h"
#include "daemonclient.h"
#include "readingpane.h"

#include <KLocalizedString>
#include <KMessageBox>

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace GraphMail
{

namespace
{
// A download may take a while on a slow connection (Outlook allows large attachments)
constexpr int downloadTimeoutMs = 10 * 60 * 1000;
}

EventAttachments::EventAttachments(MailboxSet *mailboxes, DaemonClient *daemon, QWidget *parent)
    : QObject(parent)
    , m_mailboxes(mailboxes)
    , m_daemon(daemon)
    , m_parent(parent)
    , m_strip(new AttachmentStrip(parent))
{
    m_strip->hide();
    connect(m_strip, &AttachmentStrip::openRequested, this, &EventAttachments::open);
    connect(m_strip, &AttachmentStrip::previewRequested, this, &EventAttachments::preview);
    connect(m_strip, &AttachmentStrip::saveRequested, this, [this](qint64 id) {
        if (refuseLink(id)) {
            return;
        }
        const QString suggested = QDir(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).filePath(fileName(row(id)));
        const QString path = QFileDialog::getSaveFileName(m_parent, i18nc("@title:window", "Save Attachment"), suggested);
        if (!path.isEmpty()) {
            saveTo(id, path);
        }
    });
    connect(m_strip, &AttachmentStrip::saveToCloudRequested, this, [this](qint64 id) {
        if (refuseLink(id)) {
            return;
        }
        const QString path = ReadingPane::askCloudSavePath(m_parent, fileName(row(id)));
        if (!path.isEmpty()) {
            saveTo(id, path);
        }
    });
    connect(m_strip, &AttachmentStrip::saveAllRequested, this, [this] {
        const QString folder = QFileDialog::getExistingDirectory(m_parent, i18nc("@title:window", "Save All Attachments"),
                                                                 QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
        if (!folder.isEmpty()) {
            saveAll(folder);
        }
    });
}

EventAttachments::~EventAttachments() = default;

AttachmentStrip *EventAttachments::strip() const
{
    return m_strip;
}

void EventAttachments::load(const QString &mailboxKey, qint64 event)
{
    m_mailboxKey = mailboxKey;
    m_event = event;
    m_rows.clear();
    m_kinds.clear();
    m_count = -2;
    // "Loading attachments..." until the list is there
    m_strip->setAttachments({}, true);
    m_strip->show();
    const QString json = QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("event"), event}}).toJson(QJsonDocument::Compact));
    m_daemon->query(mailboxKey.section(QLatin1Char('/'), 0, 0), mailboxKey.section(QLatin1Char('/'), 1), QStringLiteral("eventAttachments"), json, this, [this](const QString &reply) {
        const QJsonObject answer = QJsonDocument::fromJson(reply.toUtf8()).object();
        if (!answer.value(QLatin1String("ok")).toBool()) {
            qWarning().noquote() << "The attachments of an appointment could not be listed:" << answer.value(QLatin1String("detail")).toString();
            m_strip->setAttachments({}, false);
            m_strip->hide();
            m_count = -1;
            Q_EMIT loaded(-1);
            return;
        }
        qint64 next = 0;
        for (const QJsonValue &v : answer.value(QLatin1String("attachments")).toArray()) {
            const QJsonObject o = v.toObject();
            AttachmentRow a;
            a.id = ++next;
            a.graphId = o.value(QLatin1String("id")).toString();
            a.name = o.value(QLatin1String("name")).toString();
            a.contentType = o.value(QLatin1String("contentType")).toString();
            a.size = o.value(QLatin1String("size")).toInteger();
            a.isInline = o.value(QLatin1String("isInline")).toBool();
            const QString kind = o.value(QLatin1String("kind")).toString();
            // An Outlook item comes as MIME: the name gets .eml and it opens in the mail viewer
            if (kind == QLatin1String("item")) {
                a.contentType = QStringLiteral("message/rfc822");
            }
            m_kinds.insert(a.id, kind);
            m_rows.append(a);
        }
        const bool shown = m_strip->setAttachments(m_rows, false);
        m_strip->setVisible(shown);
        m_count = int(std::count_if(m_rows.cbegin(), m_rows.cend(), [](const AttachmentRow &a) {
            return !a.isInline;
        }));
        Q_EMIT loaded(m_count);
    });
}

QStringList EventAttachments::namesForTests() const
{
    QStringList names;
    for (const AttachmentRow &a : m_rows) {
        if (!a.isInline) {
            names.append(a.name);
        }
    }
    return names;
}

int EventAttachments::countForTests() const
{
    return m_count;
}

int EventAttachments::saveAllForTests(const QString &folder)
{
    return saveAll(folder);
}

AttachmentRow EventAttachments::row(qint64 id) const
{
    for (const AttachmentRow &a : m_rows) {
        if (a.id == id) {
            return a;
        }
    }
    return {};
}

QString EventAttachments::fileName(const AttachmentRow &a) const
{
    return ReadingPane::fileNameFor(a, {});
}

void EventAttachments::fetch(qint64 id, const QString &path, const std::function<void(bool)> &done)
{
    const AttachmentRow a = row(id);
    const QString json = QString::fromUtf8(
        QJsonDocument(QJsonObject{{QStringLiteral("event"), m_event}, {QStringLiteral("attachment"), a.graphId}, {QStringLiteral("file"), path}}).toJson(QJsonDocument::Compact));
    m_daemon->query(
        m_mailboxKey.section(QLatin1Char('/'), 0, 0),
        m_mailboxKey.section(QLatin1Char('/'), 1),
        QStringLiteral("eventAttachmentFile"),
        json,
        this,
        [this, done](const QString &reply) {
            const bool ok = QJsonDocument::fromJson(reply.toUtf8()).object().value(QLatin1String("ok")).toBool();
            if (!ok) {
                problem(i18nc("@info", "The attachment could not be downloaded. Check the connection and try again."));
            }
            done(ok);
        },
        downloadTimeoutMs);
}

bool EventAttachments::refuseLink(qint64 id)
{
    // A "cloud attachment" is a link to a file in OneDrive or SharePoint: Graph gives no content
    if (m_kinds.value(id) != QLatin1String("reference")) {
        return false;
    }
    problem(i18nc("@info", "\"%1\" is a link to a file in OneDrive or SharePoint. Open the appointment in Outlook on the web to follow it.", row(id).name));
    return true;
}

QString EventAttachments::tempPath(qint64 id)
{
    if (!m_tempDir) {
        m_tempDir = std::make_unique<QTemporaryDir>(QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QStringLiteral("graphmail-XXXXXX")));
    }
    const QString path = QDir(m_tempDir->path()).filePath(QStringLiteral("%1/%2").arg(id).arg(fileName(row(id))));
    QDir().mkpath(QFileInfo(path).path());
    // Again on a second open: the copy is read only
    if (QFile::exists(path)) {
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        QFile::remove(path);
    }
    return path;
}

void EventAttachments::open(qint64 id)
{
    if (refuseLink(id)) {
        return;
    }
    const QString path = tempPath(id);
    const QString contentType = row(id).contentType;
    fetch(id, path, [this, path, contentType](bool ok) {
        if (!ok) {
            return;
        }
        // A private, read-only copy (as Outlook does): edits would be lost with the copy
        QFile::setPermissions(path, QFileDevice::ReadOwner);
        ReadingPane::openLocalFile(path, contentType, m_mailboxes, m_daemon, m_parent);
    });
}

void EventAttachments::preview(qint64 id)
{
    if (refuseLink(id)) {
        return;
    }
    const QString path = tempPath(id);
    const QString name = fileName(row(id));
    fetch(id, path, [this, id, path, name](bool ok) {
        QFile file(path);
        if (!ok || !file.open(QIODevice::ReadOnly)) {
            return;
        }
        auto *preview = new AttachmentPreview(name, file.readAll(), m_parent);
        connect(preview, &AttachmentPreview::openRequested, this, [this, id] {
            open(id);
        });
        preview->show();
    });
}

void EventAttachments::saveTo(qint64 id, const QString &path)
{
    if (refuseLink(id)) {
        Q_EMIT saved(path, false);
        return;
    }
    // Into a temporary copy first: a failed download must not cost a file that was replaced
    const QString temp = tempPath(id);
    fetch(id, temp, [this, temp, path](bool ok) {
        if (ok) {
            QFile::remove(path);
            ok = QFile::copy(temp, path);
            if (!ok) {
                problem(i18nc("@info", "Could not save %1: %2", path, QFile(path).errorString()));
            }
            QFile::remove(temp);
        }
        Q_EMIT saved(path, ok);
    });
}

int EventAttachments::saveAll(const QString &folder)
{
    int started = 0;
    // The downloads finish later: names taken in this round count as taken too
    QSet<QString> taken;
    for (const AttachmentRow &a : std::as_const(m_rows)) {
        if (a.isInline || m_kinds.value(a.id) == QLatin1String("reference")) {
            continue;
        }
        // Never overwrite: "report.pdf", then "report (1).pdf", ...
        const QFileInfo base(QDir(folder).filePath(fileName(a)));
        QString path = base.filePath();
        for (int n = 1; QFileInfo::exists(path) || taken.contains(path); ++n) {
            path = base.dir().filePath(QStringLiteral("%1 (%2)%3").arg(base.completeBaseName()).arg(n).arg(base.suffix().isEmpty() ? QString() : QLatin1Char('.') + base.suffix()));
        }
        taken.insert(path);
        saveTo(a.id, path);
        ++started;
    }
    return started;
}

void EventAttachments::problem(const QString &text)
{
    KMessageBox::error(m_parent, text);
}

}
