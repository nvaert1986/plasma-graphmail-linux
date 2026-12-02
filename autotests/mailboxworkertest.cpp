// SPDX-FileCopyrightText: 2026 plasma-graphmail-linux contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakegraphserver.h"
#include "mailboxworker.h"
#include "store.h"
#include "throttle.h"
#include "tokenprovider.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace GraphMail;

namespace
{
class StaticTokens : public GraphCore::TokenProvider
{
public:
    QString accessToken(QString *, bool) override
    {
        return QStringLiteral("token");
    }
    QString cachedAccessToken() override
    {
        return QStringLiteral("token");
    }
};

QString lastState(const QSignalSpy &spy)
{
    return spy.isEmpty() ? QString() : QJsonDocument::fromJson(spy.last().at(2).toString().toUtf8()).object().value(QLatin1String("state")).toString();
}
}

// A whole worker against the fake server, for what only shows over several sync rounds
class MailboxWorkerTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir dir;
    StaticTokens tokens;
    int counter = 0;

    // A colleague's calendar-only mailbox (docs/PHASE7.md): no mail, no contacts, no To Do
    MailboxConfig calendarOnly(const FakeGraphServer &server)
    {
        MailboxConfig config;
        config.account = QStringLiteral("acc");
        config.mailbox = QStringLiteral("abc");
        config.root = QStringLiteral("/users/abc");
        config.cacheDir = dir.path() + QStringLiteral("/worker-%1").arg(++counter);
        config.baseUrl = server.baseUrl();
        config.todo = false;
        config.mail = false;
        config.contacts = false;
        return config;
    }

private Q_SLOTS:
    void init()
    {
        GraphCore::Throttle::resetForTests();
    }

    // Without mail there is no folder tree to wait for: the calendar syncs at once
    void calendarOnlySyncsWithoutAFolderTree()
    {
        FakeGraphServer server;
        server.handler = [&server](const FakeRequest &r) {
            if (r.target.contains("/calendars?")) {
                return jsonReply(200, R"({"value":[{"id":"C1","name":"Calendar","canEdit":false,"isDefaultCalendar":true,"owner":{"address":"abc@example.com"}}]})");
            }
            if (r.target.contains("calendarView/delta")) {
                const QByteArray link = server.baseUrl().toUtf8() + "/users/abc/calendarView/delta?$deltatoken=t1";
                return jsonReply(200, R"({"value":[],"@odata.deltaLink":")" + link + R"("})");
            }
            return jsonReply(404, R"({"error":{"code":"ErrorItemNotFound","message":"m"}})");
        };
        MailboxWorker worker(calendarOnly(server), &tokens);
        QSignalSpy status(&worker, &MailboxWorker::statusChanged);
        worker.start();
        QTRY_VERIFY_WITH_TIMEOUT(std::any_of(server.requests.cbegin(), server.requests.cend(),
                                             [](const FakeRequest &r) {
                                                 return r.target.contains("calendarView/delta");
                                             }),
                                 10000);
        QTRY_COMPARE_WITH_TIMEOUT(lastState(status), QStringLiteral("idle"), 10000);
        for (const FakeRequest &r : std::as_const(server.requests)) {
            QVERIFY2(!r.target.contains("mailFolders") && !r.target.contains("contact"), r.target.constData());
        }
        worker.stop();
    }

    // 0.14.4: a colleague's calendar-only mailbox is read whole again on Sync (a fresh chain with a
    // start date), not only through its delta link
    void calendarOnlyReadsWholeOnSync()
    {
        FakeGraphServer server;
        server.handler = [&server](const FakeRequest &r) {
            if (r.target.contains("/calendars?")) {
                return jsonReply(200, R"({"value":[{"id":"C1","name":"Calendar","canEdit":false,"isDefaultCalendar":true,"owner":{"address":"abc@example.com"}}]})");
            }
            if (r.target.contains("calendarView/delta")) {
                const QByteArray link = server.baseUrl().toUtf8() + "/users/abc/calendarView/delta?$deltatoken=t1";
                return jsonReply(200, R"({"value":[],"@odata.deltaLink":")" + link + R"("})");
            }
            return jsonReply(404, R"({"error":{"code":"ErrorItemNotFound","message":"m"}})");
        };
        auto fresh = [&server] {
            return std::count_if(server.requests.cbegin(), server.requests.cend(), [](const FakeRequest &r) {
                return r.target.contains("calendarView/delta?startDateTime=");
            });
        };
        MailboxWorker worker(calendarOnly(server), &tokens);
        QSignalSpy status(&worker, &MailboxWorker::statusChanged);
        worker.start();
        QTRY_COMPARE_WITH_TIMEOUT(fresh(), 1, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(lastState(status), QStringLiteral("idle"), 10000);
        worker.syncNow();
        QTRY_COMPARE_WITH_TIMEOUT(fresh(), 2, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(lastState(status), QStringLiteral("idle"), 10000);
        worker.stop();
    }

    // The colleague takes the share away: Graph answers 404 ErrorItemNotFound. The worker says
    // "no access" and does not keep asking (the next try is an hour later)
    void calendarShareTakenAway()
    {
        FakeGraphServer server;
        server.handler = [](const FakeRequest &) {
            return jsonReply(404, R"({"error":{"code":"ErrorItemNotFound","message":"The specified object was not found in the store."}})");
        };
        MailboxWorker worker(calendarOnly(server), &tokens);
        QSignalSpy status(&worker, &MailboxWorker::statusChanged);
        worker.start();
        QTRY_COMPARE_WITH_TIMEOUT(lastState(status), QStringLiteral("noAccess"), 10000);
        const qsizetype asked = server.requests.size();
        QTest::qWait(4000);
        QCOMPARE(server.requests.size(), asked);
        for (const FakeRequest &r : std::as_const(server.requests)) {
            QVERIFY2(!r.target.contains("mailFolders") && !r.target.contains("contact"), r.target.constData());
        }
        worker.stop();
    }

    // Inbox rules (docs/PHASE9.md): the list, a new rule, a change and a delete go to the Inbox's
    // messageRules with the rule as the body
    void messageRules()
    {
        FakeGraphServer server;
        server.handler = [](const FakeRequest &r) {
            if (r.target.contains("/users/abc/mailFolders/inbox/messageRules")) {
                if (r.verb == "GET") {
                    return jsonReply(200, R"({"value":[{"id":"R1","displayName":"A","sequence":1}]})");
                }
                if (r.verb == "DELETE") {
                    return FakeReply{204, {}, {}};
                }
                return jsonReply(r.verb == "POST" ? 201 : 200, r.body);
            }
            return jsonReply(404, R"({"error":{"code":"ErrorItemNotFound","message":"m"}})");
        };
        MailboxWorker worker(calendarOnly(server), &tokens);
        QSignalSpy answers(&worker, &MailboxWorker::queryAnswered);
        worker.start();
        auto answer = [&answers](int i) {
            return QJsonDocument::fromJson(answers.at(i).at(1).toString().toUtf8()).object();
        };
        worker.query(1, QStringLiteral("messageRules"), QStringLiteral("{}"));
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), 1, 10000);
        QCOMPARE(answer(0).value(QLatin1String("body")).toObject().value(QLatin1String("value")).toArray().size(), 1);
        worker.query(2, QStringLiteral("messageRuleCreate"), QStringLiteral(R"({"rule":{"displayName":"B","actions":{"markAsRead":true}}})"));
        worker.query(3, QStringLiteral("messageRuleUpdate"), QStringLiteral(R"({"id":"R1","rule":{"isEnabled":false}})"));
        worker.query(4, QStringLiteral("messageRuleDelete"), QStringLiteral(R"({"id":"R1"})"));
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), 4, 10000);
        for (int i = 1; i < 4; ++i) {
            QVERIFY(answer(i).value(QLatin1String("ok")).toBool());
        }
        QHash<QByteArray, QByteArray> seen;
        for (const FakeRequest &r : std::as_const(server.requests)) {
            if (r.target.contains("messageRules")) {
                seen.insert(r.verb, r.target + ' ' + r.body);
            }
        }
        QVERIFY(seen.value("POST").endsWith(R"( {"actions":{"markAsRead":true},"displayName":"B"})"));
        QVERIFY(seen.value("PATCH").contains("/messageRules/R1 {\"isEnabled\":false}"));
        QVERIFY(seen.value("DELETE").contains("/messageRules/R1"));
        worker.stop();
    }

    // 0.14.8: a folder moved, renamed or deleted is in the cache (and the folder pane redraws) as
    // soon as Microsoft 365 answers; the tree's delta, which can lag behind under load, is not
    // waited for (here it never answers)
    void folderChangesShowAtOnce()
    {
        FakeGraphServer server;
        QStringList asked;
        server.handler = [&asked](const FakeRequest &r) {
            asked.append(QString::fromUtf8(r.verb + ' ' + r.target));
            if (r.verb == "POST" && r.target.endsWith("/move")) {
                return jsonReply(201, R"({"id":"x"})");
            }
            if (r.verb == "PATCH" && r.target.contains("/mailFolders/F-a")) {
                return jsonReply(200, R"({"id":"F-a"})");
            }
            return jsonReply(404, R"({"error":{"code":"ErrorItemNotFound","message":"m"}})");
        };
        MailboxConfig config;
        config.account = QStringLiteral("acc");
        config.mailbox = QStringLiteral("me");
        config.root = QStringLiteral("/me");
        config.cacheDir = dir.path() + QStringLiteral("/worker-%1").arg(++counter);
        config.baseUrl = server.baseUrl();
        config.todo = false;
        config.calendar = false;
        config.contacts = false;
        config.typeCheckDelaySeconds = 3600;
        qint64 a = 0;
        qint64 b = 0;
        {
            QDir().mkpath(config.cacheDir);
            Store seed;
            QString error;
            QVERIFY(seed.open(config.cacheDir + QStringLiteral("/cache.db"), Store::Mode::ReadWrite, &error));
            seed.upsertFolder({0, QStringLiteral("F-inbox"), QStringLiteral("ROOT"), QStringLiteral("Inbox"), QStringLiteral("inbox"), 0, 0});
            seed.upsertFolder({0, QStringLiteral("F-deleted"), QStringLiteral("ROOT"), QStringLiteral("Deleted Items"), QStringLiteral("deleteditems"), 0, 0});
            a = seed.upsertFolder({0, QStringLiteral("F-a"), QStringLiteral("ROOT"), QStringLiteral("Projects"), {}, 0, 0});
            b = seed.upsertFolder({0, QStringLiteral("F-b"), QStringLiteral("ROOT"), QStringLiteral("Archive 2025"), {}, 0, 0});
        }
        MailboxWorker worker(config, &tokens);
        QSignalSpy answers(&worker, &MailboxWorker::queryAnswered);
        QSignalSpy changed(&worker, &MailboxWorker::collectionChanged);
        worker.start();
        Store reader;
        QString error;
        QVERIFY(reader.open(config.cacheDir + QStringLiteral("/cache.db"), Store::Mode::ReadOnly, &error));
        auto treeSignals = [&changed] {
            return std::count_if(changed.cbegin(), changed.cend(), [](const QList<QVariant> &args) {
                return args.at(2).toString() == QLatin1String("tree");
            });
        };
        auto ask = [&](quint64 id, const QJsonObject &args) {
            worker.query(id, QStringLiteral("folderChange"), QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact)));
            QTRY_VERIFY_WITH_TIMEOUT(std::any_of(answers.cbegin(), answers.cend(), [id](const QList<QVariant> &r) {
                return r.at(0).toULongLong() == id;
            }), 10000);
        };
        // Into another folder
        const auto before = treeSignals();
        ask(1, {{QStringLiteral("folder"), a}, {QStringLiteral("action"), QStringLiteral("move")}, {QStringLiteral("target"), b}});
        QCOMPARE(reader.folder(a)->parentGraphId, QStringLiteral("F-b"));
        QCOMPARE(treeSignals(), before + 1);
        // Back to the top of the mailbox: the Inbox's parent
        ask(2, {{QStringLiteral("folder"), a}, {QStringLiteral("action"), QStringLiteral("move")}, {QStringLiteral("target"), 0}});
        QCOMPARE(reader.folder(a)->parentGraphId, QStringLiteral("ROOT"));
        // Renamed
        ask(3, {{QStringLiteral("folder"), a}, {QStringLiteral("action"), QStringLiteral("rename")}, {QStringLiteral("name"), QStringLiteral("Projects 2026")}});
        QCOMPARE(reader.folder(a)->name, QStringLiteral("Projects 2026"));
        // Deleted: under Deleted Items
        ask(4, {{QStringLiteral("folder"), b}, {QStringLiteral("action"), QStringLiteral("delete")}});
        QCOMPARE(reader.folder(b)->parentGraphId, QStringLiteral("F-deleted"));
        QVERIFY(asked.contains(QStringLiteral("POST /v1.0/me/mailFolders/F-a/move")));
        worker.stop();
    }

    // 0.14.6: an appointment's attachments are listed through its calendar (kind file, item or
    // reference; content bytes not asked for), and one is downloaded into the file the app names
    void eventAttachments()
    {
        FakeGraphServer server;
        server.handler = [&server](const FakeRequest &r) {
            if (r.target.contains("/calendars?")) {
                return jsonReply(200, R"({"value":[{"id":"C1","name":"Calendar","canEdit":true,"isDefaultCalendar":true,"owner":{"address":"abc@example.com"}}]})");
            }
            if (r.target.contains("calendarView/delta")) {
                const QByteArray link = server.baseUrl().toUtf8() + "/users/abc/calendarView/delta?$deltatoken=t1";
                return jsonReply(200,
                                 R"({"value":[{"id":"E1","subject":"Planning","type":"singleInstance","hasAttachments":true,)"
                                 R"("start":{"dateTime":"2026-12-01T09:00:00.0000000","timeZone":"UTC"},"end":{"dateTime":"2026-12-01T10:00:00.0000000","timeZone":"UTC"}}],)"
                                 R"("@odata.deltaLink":")"
                                     + link + R"("})");
            }
            if (r.target.contains("/calendars/C1/events/E1/attachments?")) {
                // (built, not a raw string: moc trips over "#" inside raw strings)
                const auto attachment = [](const QString &type, const QString &id, const QString &name, const QString &contentType, int size) {
                    return QJsonObject{{QStringLiteral("@odata.type"), QString(QStringLiteral("#microsoft.graph.") + type)},
                                       {QStringLiteral("id"), id},
                                       {QStringLiteral("name"), name},
                                       {QStringLiteral("contentType"), contentType.isEmpty() ? QJsonValue() : QJsonValue(contentType)},
                                       {QStringLiteral("size"), size},
                                       {QStringLiteral("isInline"), false}};
                };
                const QJsonArray list{attachment(QStringLiteral("fileAttachment"), QStringLiteral("A1"), QStringLiteral("agenda.pdf"), QStringLiteral("application/pdf"), 5),
                                      attachment(QStringLiteral("itemAttachment"), QStringLiteral("A2"), QStringLiteral("Minutes"), {}, 900),
                                      attachment(QStringLiteral("referenceAttachment"), QStringLiteral("A3"), QStringLiteral("plan.xlsx"), {}, 0)};
                return jsonReply(200, QJsonDocument(QJsonObject{{QStringLiteral("value"), list}}).toJson(QJsonDocument::Compact));
            }
            if (r.target.contains("/calendars/C1/events/E1/attachments/A1/")) {
                return FakeReply{200, {{"Content-Type", "application/pdf"}}, "%PDF-"};
            }
            return jsonReply(404, R"({"error":{"code":"ErrorItemNotFound","message":"m"}})");
        };
        const MailboxConfig config = calendarOnly(server);
        MailboxWorker worker(config, &tokens);
        QSignalSpy status(&worker, &MailboxWorker::statusChanged);
        QSignalSpy answers(&worker, &MailboxWorker::queryAnswered);
        worker.start();
        QTRY_COMPARE_WITH_TIMEOUT(lastState(status), QStringLiteral("idle"), 10000);
        qint64 event = 0;
        {
            Store store;
            QString error;
            QVERIFY2(store.open(config.cacheDir + QStringLiteral("/cache.db"), Store::Mode::ReadOnly, &error), qPrintable(error));
            const std::optional<EventRow> row = store.eventByGraphId(QStringLiteral("E1"));
            QVERIFY(row);
            event = row->id;
        }
        auto answer = [&answers](int i) {
            return QJsonDocument::fromJson(answers.at(i).at(1).toString().toUtf8()).object();
        };
        worker.query(1, QStringLiteral("eventAttachments"), QStringLiteral(R"({"event":%1})").arg(event));
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), 1, 10000);
        QVERIFY(answer(0).value(QLatin1String("ok")).toBool());
        const QJsonArray list = answer(0).value(QLatin1String("attachments")).toArray();
        QCOMPARE(list.size(), 3);
        QCOMPARE(list.at(0).toObject().value(QLatin1String("name")).toString(), QStringLiteral("agenda.pdf"));
        QCOMPARE(list.at(0).toObject().value(QLatin1String("kind")).toString(), QStringLiteral("file"));
        QCOMPARE(list.at(0).toObject().value(QLatin1String("size")).toInteger(), 5);
        QCOMPARE(list.at(1).toObject().value(QLatin1String("kind")).toString(), QStringLiteral("item"));
        QCOMPARE(list.at(2).toObject().value(QLatin1String("kind")).toString(), QStringLiteral("reference"));
        // The list never asks for the content (contentBytes)
        for (const FakeRequest &r : std::as_const(server.requests)) {
            if (r.target.contains("/attachments?")) {
                QVERIFY2(r.target.contains("select=id,name,contentType,size,isInline"), r.target.constData());
            }
        }

        const QString file = dir.path() + QStringLiteral("/agenda.pdf");
        worker.query(2, QStringLiteral("eventAttachmentFile"), QStringLiteral(R"({"event":%1,"attachment":"A1","file":"%2"})").arg(event).arg(file));
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), 2, 10000);
        QVERIFY(answer(1).value(QLatin1String("ok")).toBool());
        QCOMPARE(answer(1).value(QLatin1String("bytes")).toInteger(), 5);
        QFile saved(file);
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), QByteArray("%PDF-"));

        // One Exchange no longer has: not ok, and no half file left behind
        const QString gone = dir.path() + QStringLiteral("/gone.pdf");
        worker.query(3, QStringLiteral("eventAttachmentFile"), QStringLiteral(R"({"event":%1,"attachment":"A9","file":"%2"})").arg(event).arg(gone));
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), 3, 10000);
        QVERIFY(!answer(2).value(QLatin1String("ok")).toBool());
        QVERIFY(!QFile::exists(gone));
        // An event the cache does not know
        worker.query(4, QStringLiteral("eventAttachments"), QStringLiteral(R"({"event":987654})"));
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), 4, 10000);
        QVERIFY(!answer(3).value(QLatin1String("ok")).toBool());
        worker.stop();
    }

    // 0.14.4: Graph's search hits the cache does not have are fetched and stored in their folder, so
    // the app lists them; a hit in a folder the cache does not know stays out
    void searchStoresMissingHits()
    {
        FakeGraphServer server;
        server.handler = [&server](const FakeRequest &r) {
            const QByteArray base = server.baseUrl().toUtf8();
            if (r.target.contains("/mailFolders/delta")) {
                return jsonReply(200, R"({"value":[{"id":"F1","displayName":"Inbox","totalItemCount":0,"unreadItemCount":0}],"@odata.deltaLink":")" + base
                                          + R"(/users/abc/mailFolders/delta?$deltatoken=t"})");
            }
            if (r.target.contains("/messages/delta") || (r.target.contains("/messages?") && r.target.contains("receivedDateTime"))) {
                return jsonReply(200, R"({"value":[],"@odata.deltaLink":")" + base + R"(/users/abc/mailFolders/F1/messages/delta?$deltatoken=m"})");
            }
            if (r.target.contains("$search=")) {
                return jsonReply(200, R"({"value":[{"id":"IMM1"},{"id":"IMM2"}]})");
            }
            if (r.target.contains("/messages/IMM1?")) {
                return jsonReply(200, R"({"id":"IMM1","parentFolderId":"F1","subject":"Old invoice","receivedDateTime":"2020-01-02T03:04:05Z","changeKey":"k1"})");
            }
            if (r.target.contains("/messages/IMM2?")) {
                return jsonReply(200, R"({"id":"IMM2","parentFolderId":"FX","subject":"Elsewhere","receivedDateTime":"2020-01-02T03:04:05Z","changeKey":"k2"})");
            }
            return jsonReply(404, R"({"error":{"code":"ErrorItemNotFound","message":"m"}})");
        };
        MailboxConfig config = calendarOnly(server);
        config.mail = true;
        config.calendar = false;
        MailboxWorker worker(config, &tokens);
        QSignalSpy status(&worker, &MailboxWorker::statusChanged);
        QSignalSpy answers(&worker, &MailboxWorker::queryAnswered);
        worker.start();
        QTRY_COMPARE_WITH_TIMEOUT(lastState(status), QStringLiteral("idle"), 10000);
        worker.query(1, QStringLiteral("search"), QStringLiteral(R"({"kql":"invoice","max":10})"));
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), 1, 10000);
        const QJsonObject answer = QJsonDocument::fromJson(answers.at(0).at(1).toString().toUtf8()).object();
        QVERIFY(answer.value(QLatin1String("ok")).toBool());
        QCOMPARE(answer.value(QLatin1String("ids")).toArray().size(), 2);
        worker.stop();
        Store store;
        QString error;
        QVERIFY2(store.open(config.cacheDir + QStringLiteral("/cache.db"), Store::Mode::ReadOnly, &error), qPrintable(error));
        const std::optional<MessageRow> found = store.messageByGraphId(QStringLiteral("IMM1"));
        QVERIFY(found);
        QCOMPARE(found->subject, QStringLiteral("Old invoice"));
        QVERIFY(!store.messageByGraphId(QStringLiteral("IMM2")));
    }

    // Imports (docs/PHASE9B.md): containers made or found, the default To Do list, items posted to
    // the right collection, mail folders found on 409, the archive folder only when Exchange keeps it
    void importQueries()
    {
        FakeGraphServer server;
        server.handler = [](const FakeRequest &r) {
            const QByteArray t = r.target;
            if (r.verb == "POST" && t.endsWith("/users/abc/contactFolders")) {
                return jsonReply(409, R"({"error":{"code":"ErrorFolderExists","message":"exists"}})");
            }
            if (r.verb == "GET" && t.contains("/users/abc/contactFolders?")) {
                return jsonReply(200, R"({"value":[{"id":"CF0","displayName":"Other"},{"id":"CF1","displayName":"example - contacts"}]})");
            }
            if (r.verb == "POST" && t.endsWith("/users/abc/calendars")) {
                return jsonReply(201, R"({"id":"CAL1"})");
            }
            if (r.verb == "GET" && t.contains("/users/abc/todo/lists")) {
                return jsonReply(200, R"({"value":[{"id":"L0","wellknownListName":"none"},{"id":"L1","wellknownListName":"defaultList"}]})");
            }
            if (r.verb == "POST" && (t.endsWith("/users/abc/contactFolders/CF1/contacts") || t.endsWith("/users/abc/events") || t.endsWith("/users/abc/todo/lists/L1/tasks"))) {
                return jsonReply(201, R"({"id":"NEW"})");
            }
            if (r.verb == "POST" && t.endsWith("/users/abc/mailFolders/msgfolderroot/childFolders")) {
                return jsonReply(409, R"({"error":{"code":"ErrorFolderExists","message":"exists"}})");
            }
            if (r.verb == "GET" && t.contains("/users/abc/mailFolders/msgfolderroot/childFolders?")) {
                return jsonReply(200, R"({"value":[{"id":"F1"}]})");
            }
            if (r.verb == "PATCH" && t.endsWith("/users/abc/mailboxSettings")) {
                // Exchange answering OK but keeping its own folder
                return jsonReply(200, R"({"archiveFolder":"OLD"})");
            }
            return jsonReply(404, R"({"error":{"code":"ErrorItemNotFound","message":"m"}})");
        };
        MailboxWorker worker(calendarOnly(server), &tokens);
        QSignalSpy answers(&worker, &MailboxWorker::queryAnswered);
        worker.start();
        const QStringList queries{
            QStringLiteral(R"(containerCreate|{"kind":"contact","name":"Example - Contacts"})"),
            QStringLiteral(R"(containerCreate|{"kind":"event","name":"Example - Calendar"})"),
            QStringLiteral(R"(defaultTaskList|{})"),
            QStringLiteral(R"(importItem|{"kind":"contact","container":"CF1","item":{"givenName":"Alice"}})"),
            QStringLiteral(R"(importItem|{"kind":"event","container":"","item":{"subject":"Example"}})"),
            QStringLiteral(R"(importItem|{"kind":"task","container":"L1","item":{"title":"Example"}})"),
            QStringLiteral(R"(importItem|{"kind":"task","container":"","item":{"title":"Example"}})"),
            QStringLiteral(R"(folderCreate|{"parent":"msgfolderroot","name":"Inbox"})"),
            QStringLiteral(R"(archiveFolderSet|{"folder":"NEWARCHIVE"})"),
        };
        for (int i = 0; i < queries.size(); ++i) {
            worker.query(quint64(i + 1), queries.at(i).section(QLatin1Char('|'), 0, 0), queries.at(i).section(QLatin1Char('|'), 1));
            QTRY_COMPARE_WITH_TIMEOUT(answers.size(), i + 1, 10000);
        }
        auto answer = [&answers](int i) {
            return QJsonDocument::fromJson(answers.at(i).at(1).toString().toUtf8()).object();
        };
        QCOMPARE(answer(0).value(QLatin1String("id")).toString(), QStringLiteral("CF1"));
        QCOMPARE(answer(1).value(QLatin1String("id")).toString(), QStringLiteral("CAL1"));
        QCOMPARE(answer(2).value(QLatin1String("id")).toString(), QStringLiteral("L1"));
        for (int i = 3; i <= 5; ++i) {
            QVERIFY2(answer(i).value(QLatin1String("ok")).toBool(), qPrintable(queries.at(i)));
        }
        // A task needs its list
        QVERIFY(!answer(6).value(QLatin1String("ok")).toBool());
        QCOMPARE(answer(7).value(QLatin1String("id")).toString(), QStringLiteral("F1"));
        QVERIFY(!answer(8).value(QLatin1String("ok")).toBool());
        const auto posted = std::find_if(server.requests.cbegin(), server.requests.cend(), [](const FakeRequest &r) {
            return r.target.endsWith("/calendars");
        });
        QCOMPARE(QJsonDocument::fromJson(posted->body).object().value(QLatin1String("name")).toString(), QStringLiteral("Example - Calendar"));
        worker.stop();
    }

    // Automatic replies (docs/PHASE9.md): read and saved through /mailboxSettings; the answer
    // carries Graph's body or the reason it was refused
    void mailboxSettings()
    {
        FakeGraphServer server;
        server.handler = [](const FakeRequest &r) {
            if (r.target.endsWith("/users/abc/mailboxSettings")) {
                if (r.verb == "PATCH") {
                    return jsonReply(200, r.body);
                }
                return jsonReply(200, R"({"automaticRepliesSetting":{"status":"disabled","externalAudience":"all"}})");
            }
            return jsonReply(404, R"({"error":{"code":"ErrorItemNotFound","message":"m"}})");
        };
        MailboxWorker worker(calendarOnly(server), &tokens);
        QSignalSpy answers(&worker, &MailboxWorker::queryAnswered);
        worker.start();
        worker.query(1, QStringLiteral("mailboxSettings"), QStringLiteral("{}"));
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), 1, 10000);
        QJsonObject answer = QJsonDocument::fromJson(answers.at(0).at(1).toString().toUtf8()).object();
        QVERIFY(answer.value(QLatin1String("ok")).toBool());
        QCOMPARE(answer.value(QLatin1String("body")).toObject().value(QLatin1String("automaticRepliesSetting")).toObject().value(QLatin1String("status")).toString(),
                 QStringLiteral("disabled"));

        const QByteArray settings = R"({"settings":{"automaticRepliesSetting":{"status":"alwaysEnabled","internalReplyMessage":"<p>Away</p>"}}})";
        worker.query(2, QStringLiteral("mailboxSettingsUpdate"), QString::fromUtf8(settings));
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), 2, 10000);
        answer = QJsonDocument::fromJson(answers.at(1).at(1).toString().toUtf8()).object();
        QVERIFY(answer.value(QLatin1String("ok")).toBool());
        const auto patch = std::find_if(server.requests.cbegin(), server.requests.cend(), [](const FakeRequest &r) {
            return r.verb == "PATCH";
        });
        QVERIFY(patch != server.requests.cend());
        QCOMPARE(QJsonDocument::fromJson(patch->body).object().value(QLatin1String("automaticRepliesSetting")).toObject().value(QLatin1String("status")).toString(),
                 QStringLiteral("alwaysEnabled"));

        // Another mailbox's settings: Graph refuses them
        server.handler = [](const FakeRequest &) {
            return jsonReply(403, R"({"error":{"code":"ErrorAccessDenied","message":"Access is denied."}})");
        };
        worker.query(3, QStringLiteral("mailboxSettings"), QStringLiteral("{}"));
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), 3, 10000);
        answer = QJsonDocument::fromJson(answers.at(2).at(1).toString().toUtf8()).object();
        QVERIFY(!answer.value(QLatin1String("ok")).toBool());
        QVERIFY(!answer.value(QLatin1String("problem")).toString().isEmpty());
        worker.stop();
    }
};

QTEST_GUILESS_MAIN(MailboxWorkerTest)

#include "mailboxworkertest.moc"
