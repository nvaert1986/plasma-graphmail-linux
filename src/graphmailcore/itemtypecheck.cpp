// SPDX-FileCopyrightText: 2026 plasma-graphmail-linux contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "itemtypecheck.h"
#include "graphmapper.h"
#include "graphutil.h"
#include "graphmail_debug.h"

#include <QDateTime>
#include <QJsonArray>
#include <QTimeZone>

using namespace GraphCore;

namespace GraphMail
{

ItemTypeCheck::ItemTypeCheck(SyncContext *ctx, QObject *parent)
    : QObject(parent)
    , m_ctx(ctx)
{
}

void ItemTypeCheck::run(qint64 since, const std::function<void(const Result &)> &done)
{
    m_done = done;
    m_result = {};
    QString url = m_ctx->root + QStringLiteral("/messages?$select=id&$top=") + QString::number(pageSize);
    if (since > 0) {
        url += QStringLiteral("&$filter=receivedDateTime ge ") + QDateTime::fromMSecsSinceEpoch(since, QTimeZone::UTC).toString(Qt::ISODate);
    }
    page(url);
}

void ItemTypeCheck::page(const QString &url)
{
    GraphRequest *request = m_ctx->client->start({"GET", url, {}, {Prefer::header({Prefer::immutableId()})}, true, nullptr});
    connect(request, &GraphRequest::finished, this, [this, request] {
        const GraphResponse response = request->response();
        request->deleteLater();
        if (!response.ok()) {
            m_result.networkError = response.isNetworkError();
            m_result.error = response.describe();
            finish();
            return;
        }
        const QJsonObject json = response.json();
        const QJsonArray value = json.value(QLatin1String("value")).toArray();
        QHash<QString, int> types;
        types.reserve(value.size());
        for (const QJsonValue &v : value) {
            const QJsonObject item = v.toObject();
            const QString id = item.value(QLatin1String("id")).toString();
            if (!id.isEmpty()) {
                types.insert(id, Mapper::messageItemType(item));
            }
        }
        m_result.checked += int(types.size());
        m_result.corrected += m_ctx->store->setItemTypes(types, &m_result.folders);
        const QString next = json.value(QLatin1String("@odata.nextLink")).toString();
        if (!next.isEmpty()) {
            page(next);
            return;
        }
        m_result.ok = true;
        finish();
    });
}

void ItemTypeCheck::finish()
{
    if (m_done) {
        const auto done = std::move(m_done);
        m_done = nullptr;
        done(m_result);
    }
}

}
