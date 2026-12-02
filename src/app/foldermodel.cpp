// SPDX-FileCopyrightText: 2026 plasma-graphmail-linux contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "foldermodel.h"
#include "avatar.h"
#include "mailboxset.h"
#include "messagelistmodel.h"

#include <KLocalizedString>
#include <KSharedConfig>
#include <KConfigGroup>

#include <QCollator>
#include <QHash>
#include <QIcon>
#include <QMimeData>
#include <QUrl>

namespace GraphMail
{

namespace
{
// Outlook's order of the well-known folders; everything else after them
int rank(const QString &wellKnown)
{
    static const QStringList order{QStringLiteral("inbox"),
                                   QStringLiteral("drafts"),
                                   QStringLiteral("sentitems"),
                                   QStringLiteral("deleteditems"),
                                   QStringLiteral("archive"),
                                   QStringLiteral("junkemail"),
                                   QStringLiteral("outbox")};
    const qsizetype i = order.indexOf(wellKnown);
    return i < 0 ? 100 : int(i);
}

QIcon folderIcon(const QString &wellKnown)
{
    if (wellKnown == QLatin1String("inbox")) {
        return QIcon::fromTheme(QStringLiteral("mail-folder-inbox"));
    }
    if (wellKnown == QLatin1String("drafts")) {
        return QIcon::fromTheme(QStringLiteral("document-edit"));
    }
    if (wellKnown == QLatin1String("sentitems")) {
        return QIcon::fromTheme(QStringLiteral("mail-folder-sent"));
    }
    if (wellKnown == QLatin1String("deleteditems")) {
        return QIcon::fromTheme(QStringLiteral("user-trash"));
    }
    if (wellKnown == QLatin1String("archive")) {
        return QIcon::fromTheme(QStringLiteral("archive-insert"));
    }
    if (wellKnown == QLatin1String("junkemail")) {
        return QIcon::fromTheme(QStringLiteral("mail-mark-junk"));
    }
    if (wellKnown == QLatin1String("outbox")) {
        return QIcon::fromTheme(QStringLiteral("mail-folder-outbox"));
    }
    if (wellKnown == QLatin1String("favorites")) {
        return QIcon::fromTheme(QStringLiteral("starred-symbolic"));
    }
    if (wellKnown == QLatin1String("allinboxes")) {
        return QIcon::fromTheme(QStringLiteral("mail-folder-inbox"));
    }
    if (wellKnown == QLatin1String("searchfolders") || wellKnown == QLatin1String("searchfolder")) {
        return QIcon::fromTheme(QStringLiteral("folder-saved-search"));
    }
    return QIcon::fromTheme(QStringLiteral("folder"));
}
}

bool FolderModel::isSystemFolder(const QString &name, const QString &wellKnown)
{
    if (wellKnown == QLatin1String("conversationhistory") || wellKnown == QLatin1String("syncissues")) {
        return true;
    }
    // Folders without a Graph role, in English and Dutch (the languages seen in the mailboxes)
    static const QStringList names{
        QStringLiteral("Working Set"),
        QStringLiteral("Quick Step Settings"),
        QStringLiteral("Instellingen voor snelle stappen"),
        QStringLiteral("RSS Subscriptions"),
        QStringLiteral("RSS Feeds"),
        QStringLiteral("RSS-feeds"),
        QStringLiteral("RSS-kanalen"),
        QStringLiteral("Infected Items"),
        QStringLiteral("Geïnfecteerde items"),
        QStringLiteral("Detected Items"),
        QStringLiteral("Gedetecteerde items"),
        QStringLiteral("Conversation History"),
        QStringLiteral("Gesprekgeschiedenis"),
        QStringLiteral("Sync Issues"),
        QStringLiteral("Problemen met synchronisatie"),
        QStringLiteral("Social Activity Notifications"),
        QStringLiteral("Yammer Root"),
    };
    return names.contains(name, Qt::CaseInsensitive);
}

void FolderModel::setShowAllFolders(bool show)
{
    if (show != m_showAll) {
        m_showAll = show;
        reload();
    }
}

FolderModel::FolderModel(MailboxSet *mailboxes, QObject *parent)
    : QAbstractItemModel(parent)
    , m_mailboxes(mailboxes)
{
    reload();
    // A mailbox's photo (docs/PHASE9.md) replaces its icon
    connect(m_mailboxes, &MailboxSet::photoChanged, this, [this](const QString &key) {
        const QModelIndex index = indexForPath(key);
        if (index.isValid()) {
            Q_EMIT dataChanged(index, index, {Qt::DecorationRole});
        }
    });
}

FolderModel::~FolderModel() = default;

void FolderModel::sortChildren(Node *node)
{
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(node->children.begin(), node->children.end(), [&collator](const std::unique_ptr<Node> &a, const std::unique_ptr<Node> &b) {
        const int ra = rank(a->wellKnown);
        const int rb = rank(b->wellKnown);
        return ra != rb ? ra < rb : collator.compare(a->name, b->name) < 0;
    });
    for (auto &child : node->children) {
        sortChildren(child.get());
    }
}

void FolderModel::reload()
{
    beginResetModel();
    m_root.children.clear();
    const QList<MailboxInfo> mailboxes = m_mailboxes->mailboxes();
    for (const MailboxInfo &info : mailboxes) {
        // A calendar-only mailbox has no folders to show
        if (!info.mail) {
            continue;
        }
        auto mailboxNode = std::make_unique<Node>();
        mailboxNode->isMailbox = true;
        mailboxNode->mailboxKey = info.key();
        mailboxNode->name = info.label();
        mailboxNode->parent = &m_root;

        if (Store *store = m_mailboxes->store(info.key())) {
            const QList<FolderRow> folders = store->folders();
            const QHash<qint64, int> unread = store->unreadCounts();
            const QHash<qint64, int> totals = store->totalCounts();
            QHash<QString, Node *> byGraphId;
            std::vector<std::unique_ptr<Node>> nodes;
            for (const FolderRow &f : folders) {
                auto node = std::make_unique<Node>();
                node->mailboxKey = info.key();
                node->folder = f.id;
                node->graphId = f.graphId;
                node->name = f.name;
                node->wellKnown = f.wellKnown;
                node->unread = unread.value(f.id);
                node->total = totals.value(f.id, f.total);
                byGraphId.insert(f.graphId, node.get());
                nodes.push_back(std::move(node));
            }
            // Parents by graph id; folders whose parent is not listed (the mailbox root) go on top
            for (std::size_t i = 0; i < nodes.size(); ++i) {
                const QString parentId = folders.at(qsizetype(i)).parentGraphId;
                Node *parent = byGraphId.value(parentId, mailboxNode.get());
                if (parent == nodes[i].get()) {
                    parent = mailboxNode.get();
                }
                nodes[i]->parent = parent;
            }
            // Move each node into its parent; parents may come after children in the list, which
            // is fine: moving the unique_ptr leaves the node itself (and pointers to it) in place
            for (auto &node : nodes) {
                // A hidden system folder is not attached: it and its subfolders disappear with
                // the vector
                if (!m_showAll && isSystemFolder(node->name, node->wellKnown)) {
                    continue;
                }
                Node *parent = node->parent;
                parent->children.push_back(std::move(node));
            }
        }
        sortChildren(mailboxNode.get());
        // Outlook's search folders, below the folders as in Outlook ("Search Folders")
        if (m_searchFolders.contains(info.key())) {
            auto group = std::make_unique<Node>();
            group->mailboxKey = info.key();
            group->wellKnown = QStringLiteral("searchfolders");
            group->name = i18nc("@item folder pane", "Search Folders");
            group->parent = mailboxNode.get();
            const QList<SearchFolderInfo> searchFolders = m_searchFolders.value(info.key());
            for (const SearchFolderInfo &sf : searchFolders) {
                auto node = std::make_unique<Node>();
                node->mailboxKey = info.key();
                node->wellKnown = QStringLiteral("searchfolder");
                node->graphId = sf.id;
                node->name = sf.name;
                node->filter = sf.filter;
                node->parent = group.get();
                group->children.push_back(std::move(node));
            }
            mailboxNode->children.push_back(std::move(group));
        }
        m_root.children.push_back(std::move(mailboxNode));
    }
    // Favorites on top, as in Outlook: All Inboxes when there is more than one, then the user's
    auto favorites = std::make_unique<Node>();
    favorites->wellKnown = QStringLiteral("favorites");
    favorites->name = i18nc("@item folder pane", "Favorites");
    favorites->parent = &m_root;
    if (m_root.children.size() > 1) {
        auto all = std::make_unique<Node>();
        all->wellKnown = QStringLiteral("allinboxes");
        all->name = i18nc("@item folder pane, the Inboxes of every mailbox", "All Inboxes");
        all->parent = favorites.get();
        favorites->children.push_back(std::move(all));
    }
    const QStringList chosen = FolderModel::favorites();
    for (const QString &entry : chosen) {
        const QString key = entry.section(QLatin1Char('|'), 0, 0);
        const QString graphId = entry.section(QLatin1Char('|'), 1);
        const Node *source = findNode(&m_root, [&](const Node *n) {
            return !n->isMailbox && n->mailboxKey == key && n->graphId == graphId && n->folder != 0;
        });
        if (!source) {
            continue;
        }
        auto copy = std::make_unique<Node>();
        copy->mailboxKey = source->mailboxKey;
        copy->folder = source->folder;
        copy->graphId = source->graphId;
        copy->wellKnown = source->wellKnown;
        copy->unread = source->unread;
        copy->total = source->total;
        copy->favorite = true;
        // Another mailbox's folder says whose it is
        const std::optional<MailboxInfo> box = m_mailboxes->mailbox(key);
        copy->name = box && !box->own ? i18nc("@item folder pane, %1 a folder, %2 a mailbox", "%1 (%2)", source->name, box->label()) : source->name;
        copy->parent = favorites.get();
        favorites->children.push_back(std::move(copy));
    }
    if (!favorites->children.empty()) {
        m_root.children.insert(m_root.children.begin(), std::move(favorites));
    }
    endResetModel();
}

QString FolderModel::pathOf(const Node *node)
{
    if (node->wellKnown == QLatin1String("searchfolders")) {
        return node->mailboxKey + QStringLiteral("/searchfolders");
    }
    if (node->wellKnown == QLatin1String("searchfolder")) {
        return node->mailboxKey + QStringLiteral("/searchfolder:") + node->graphId;
    }
    if (node->wellKnown == QLatin1String("favorites") || node->wellKnown == QLatin1String("allinboxes")) {
        return node->wellKnown;
    }
    if (node->favorite) {
        return QStringLiteral("favorite:") + node->mailboxKey + QLatin1Char('/') + QString::number(node->folder);
    }
    return node->isMailbox ? node->mailboxKey : node->mailboxKey + QLatin1Char('/') + QString::number(node->folder);
}

bool FolderModel::showsTotal(const QString &mailboxKey, const QString &graphId, const QString &wellKnown)
{
    const QString chosen = KSharedConfig::openConfig(QStringLiteral("graphmailrc"), KConfig::NoGlobals)
                               ->group(QStringLiteral("FolderCount"))
                               .readEntry(mailboxKey + QLatin1Char('|') + graphId, QString());
    if (!chosen.isEmpty()) {
        return chosen == QLatin1String("total");
    }
    return wellKnown == QLatin1String("drafts") || wellKnown == QLatin1String("outbox");
}

void FolderModel::setShowsTotal(const QString &mailboxKey, const QString &graphId, bool total)
{
    KConfigGroup group = KSharedConfig::openConfig(QStringLiteral("graphmailrc"), KConfig::NoGlobals)->group(QStringLiteral("FolderCount"));
    group.writeEntry(mailboxKey + QLatin1Char('|') + graphId, total ? QStringLiteral("total") : QStringLiteral("unread"));
    group.sync();
}

QStringList FolderModel::favorites()
{
    return KSharedConfig::openConfig(QStringLiteral("graphmailrc"), KConfig::NoGlobals)->group(QStringLiteral("Folders")).readEntry("Favorites", QStringList());
}

void FolderModel::setFavorite(const QString &mailboxKey, const QString &graphId, bool on)
{
    QStringList list = favorites();
    const QString entry = mailboxKey + QLatin1Char('|') + graphId;
    list.removeAll(entry);
    if (on) {
        list.append(entry);
    }
    KConfigGroup group = KSharedConfig::openConfig(QStringLiteral("graphmailrc"), KConfig::NoGlobals)->group(QStringLiteral("Folders"));
    group.writeEntry("Favorites", list);
    group.sync();
}

void FolderModel::setSearchFolders(const QString &mailboxKey, const QList<SearchFolderInfo> &folders)
{
    m_searchFolders.insert(mailboxKey, folders);
}

void FolderModel::updateCounts(const QString &mailboxKey)
{
    Store *store = m_mailboxes->store(mailboxKey);
    if (!store) {
        return;
    }
    const QHash<qint64, int> unread = store->unreadCounts();
    const QHash<qint64, int> totals = store->totalCounts();
    std::function<void(Node *)> visit = [&](Node *node) {
        for (auto &child : node->children) {
            if (!child->isMailbox && child->mailboxKey == mailboxKey) {
                const int count = unread.value(child->folder);
                const int total = totals.value(child->folder, child->total);
                if (count != child->unread || total != child->total) {
                    child->unread = count;
                    child->total = total;
                    const QModelIndex index = indexOf(child.get());
                    Q_EMIT dataChanged(index, index, {Qt::DisplayRole, UnreadRole, TotalRole});
                }
            }
            visit(child.get());
        }
    };
    visit(&m_root);
}

FolderModel::Node *FolderModel::nodeFor(const QModelIndex &index) const
{
    return index.isValid() ? static_cast<Node *>(index.internalPointer()) : const_cast<Node *>(&m_root);
}

QModelIndex FolderModel::indexOf(Node *node) const
{
    if (!node || node == &m_root || !node->parent) {
        return {};
    }
    const auto &siblings = node->parent->children;
    for (std::size_t row = 0; row < siblings.size(); ++row) {
        if (siblings[row].get() == node) {
            return createIndex(int(row), 0, node);
        }
    }
    return {};
}

FolderModel::Node *FolderModel::findNode(Node *node, const std::function<bool(const Node *)> &match) const
{
    for (auto &child : node->children) {
        if (match(child.get())) {
            return child.get();
        }
        if (Node *found = findNode(child.get(), match)) {
            return found;
        }
    }
    return nullptr;
}

QModelIndex FolderModel::indexForPath(const QString &pathKey) const
{
    Node *node = findNode(const_cast<Node *>(&m_root), [&pathKey](const Node *n) {
        return pathOf(n) == pathKey;
    });
    return indexOf(node);
}

QModelIndex FolderModel::indexForWellKnown(const QString &mailboxKey, const QString &wellKnown) const
{
    return indexOf(findNode(const_cast<Node *>(&m_root), [&](const Node *n) {
        return !n->isMailbox && !n->favorite && n->mailboxKey == mailboxKey && n->wellKnown == wellKnown;
    }));
}

QModelIndex FolderModel::indexForFolder(const QString &mailboxKey, qint64 folder) const
{
    return indexOf(findNode(const_cast<Node *>(&m_root), [&](const Node *n) {
        return !n->isMailbox && !n->favorite && n->mailboxKey == mailboxKey && n->folder == folder;
    }));
}

QModelIndex FolderModel::index(int row, int column, const QModelIndex &parent) const
{
    Node *node = nodeFor(parent);
    if (column != 0 || row < 0 || row >= int(node->children.size())) {
        return {};
    }
    return createIndex(row, column, node->children[std::size_t(row)].get());
}

QModelIndex FolderModel::parent(const QModelIndex &child) const
{
    if (!child.isValid()) {
        return {};
    }
    return indexOf(static_cast<Node *>(child.internalPointer())->parent);
}

int FolderModel::rowCount(const QModelIndex &parent) const
{
    if (parent.column() > 0) {
        return 0;
    }
    return int(nodeFor(parent)->children.size());
}

int FolderModel::columnCount(const QModelIndex &) const
{
    return 1;
}

Qt::ItemFlags FolderModel::flags(const QModelIndex &index) const
{
    Qt::ItemFlags flags = QAbstractItemModel::flags(index);
    if (!index.isValid()) {
        return flags;
    }
    const Node *node = nodeFor(index);
    // The mailbox takes dragged folders (to its top level); messages are refused there
    flags |= Qt::ItemIsDropEnabled;
    // A folder moves by dragging like Move Folder: Outlook's own folders keep their place
    if (!node->isMailbox && node->folder != 0 && !node->favorite && node->filter.isEmpty() && node->wellKnown.isEmpty()) {
        flags |= Qt::ItemIsDragEnabled;
    }
    return flags;
}

QStringList FolderModel::mimeTypes() const
{
    return {MessageListModel::mimeType(), folderMimeType(), QStringLiteral("text/uri-list")};
}

QString FolderModel::folderMimeType()
{
    return QStringLiteral("application/x-graphmail-folder");
}

QMimeData *FolderModel::mimeData(const QModelIndexList &indexes) const
{
    if (indexes.size() != 1 || !(flags(indexes.constFirst()) & Qt::ItemIsDragEnabled)) {
        return nullptr;
    }
    const Node *node = nodeFor(indexes.constFirst());
    auto *data = new QMimeData;
    data->setData(folderMimeType(), QString(node->mailboxKey + QLatin1Char('\n') + QString::number(node->folder)).toUtf8());
    return data;
}

Qt::DropActions FolderModel::supportedDragActions() const
{
    return Qt::MoveAction;
}

FolderModel::Node *FolderModel::folderNode(const QString &mailboxKey, qint64 folder) const
{
    return findNode(const_cast<Node *>(&m_root), [&](const Node *n) {
        return !n->isMailbox && !n->favorite && n->mailboxKey == mailboxKey && n->folder == folder;
    });
}

bool FolderModel::canMoveFolderTo(const QMimeData *data, const Node *target) const
{
    const QString text = QString::fromUtf8(data->data(folderMimeType()));
    const QString key = text.section(QLatin1Char('\n'), 0, 0);
    const qint64 folder = text.section(QLatin1Char('\n'), 1).toLongLong();
    const Node *dragged = folderNode(key, folder);
    if (!dragged || target->mailboxKey != key || target->favorite || !target->filter.isEmpty() || (!target->isMailbox && target->folder == 0)) {
        return false;
    }
    // Already there: nothing to move
    if (dragged->parent == target) {
        return false;
    }
    // Not into itself or one of its own subfolders
    for (const Node *up = target; up; up = up->parent) {
        if (up == dragged) {
            return false;
        }
    }
    return true;
}

Qt::DropActions FolderModel::supportedDropActions() const
{
    // Move for messages from the list, copy for files from the file manager
    return Qt::MoveAction | Qt::CopyAction;
}

QStringList FolderModel::messageFiles(const QMimeData *data)
{
    QStringList files;
    for (const QUrl &url : data->urls()) {
        const QString path = url.toLocalFile();
        if (!url.isLocalFile() || !(path.endsWith(QLatin1String(".msg"), Qt::CaseInsensitive) || path.endsWith(QLatin1String(".eml"), Qt::CaseInsensitive))) {
            return {};
        }
        files.append(path);
    }
    return files;
}

bool FolderModel::canDropMimeData(const QMimeData *data, Qt::DropAction, int row, int column, const QModelIndex &parent) const
{
    // Onto a folder only: a row means between two folders, which would be their parent
    if (!parent.isValid() || row != -1 || column != -1) {
        return false;
    }
    if (data->hasFormat(folderMimeType())) {
        return canMoveFolderTo(data, nodeFor(parent));
    }
    if (data->hasUrls() && !data->hasFormat(MessageListModel::mimeType())) {
        // Message files go into any mail folder (an import, docs/PHASE9B.md)
        const Node *node = nodeFor(parent);
        return !node->isMailbox && node->folder != 0 && !messageFiles(data).isEmpty();
    }
    if (!data->hasFormat(MessageListModel::mimeType())) {
        return false;
    }
    const Node *node = nodeFor(parent);
    // Graph moves messages within one mailbox only
    const QString source = QString::fromLatin1(data->data(MessageListModel::mimeType())).section(QLatin1Char('\n'), 0, 0);
    return !node->isMailbox && source == node->mailboxKey;
}

bool FolderModel::dropMimeData(const QMimeData *data, Qt::DropAction action, int row, int column, const QModelIndex &parent)
{
    if (!canDropMimeData(data, action, row, column, parent)) {
        return false;
    }
    if (data->hasFormat(folderMimeType())) {
        const Node *node = nodeFor(parent);
        const qint64 folder = QString::fromUtf8(data->data(folderMimeType())).section(QLatin1Char('\n'), 1).toLongLong();
        Q_EMIT folderMoveRequested(node->mailboxKey, folder, node->isMailbox ? 0 : node->folder);
        // The tree changes through the daemon, not through this drop
        return false;
    }
    if (data->hasUrls() && !data->hasFormat(MessageListModel::mimeType())) {
        const Node *node = nodeFor(parent);
        Q_EMIT filesDropped(node->mailboxKey, node->folder, messageFiles(data));
        return false;
    }
    const QStringList lines = QString::fromLatin1(data->data(MessageListModel::mimeType())).split(QLatin1Char('\n'));
    QList<qint64> ids;
    for (qsizetype i = 1; i < lines.size(); ++i) {
        ids.append(lines.at(i).toLongLong());
    }
    const Node *node = nodeFor(parent);
    Q_EMIT moveRequested(node->mailboxKey, node->folder, ids);
    // The list changes through the daemon, not through this drop
    return false;
}

QVariant FolderModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid()) {
        return {};
    }
    const Node *node = static_cast<Node *>(index.internalPointer());
    switch (role) {
    case Qt::DisplayRole:
        return node->name;
    case Qt::DecorationRole:
        if (node->isMailbox) {
            const QImage photo = m_mailboxes->photo(node->mailboxKey);
            const std::optional<MailboxInfo> box = photo.isNull() ? std::nullopt : m_mailboxes->mailbox(node->mailboxKey);
            return box ? QIcon(Avatar::pixmap(photo, 32, box->displayName, box->address)) : QIcon::fromTheme(QStringLiteral("mail-client"));
        }
        return folderIcon(node->wellKnown);
    case Qt::ToolTipRole:
        if (!node->isMailbox && node->unread > 0) {
            return QStringLiteral("%1 (%2)").arg(node->name).arg(node->unread);
        }
        return node->name;
    case UnreadRole:
        return node->unread;
    case TotalRole:
        return node->total;
    case ShowsTotalRole:
        return !node->isMailbox && node->folder != 0 && showsTotal(node->mailboxKey, node->graphId, node->wellKnown);
    case MailboxKeyRole:
        return node->mailboxKey;
    case FolderIdRole:
        return node->folder;
    case WellKnownRole:
        return node->wellKnown;
    case IsMailboxRole:
        return node->isMailbox;
    case PathKeyRole:
        return pathOf(node);
    case IsFavoritesGroupRole:
        return node->wellKnown == QLatin1String("favorites");
    case IsFavoriteRole:
        return node->favorite;
    case IsAllInboxesRole:
        return node->wellKnown == QLatin1String("allinboxes");
    case IsSearchGroupRole:
        return node->wellKnown == QLatin1String("searchfolders");
    case SearchFolderIdRole:
        return node->wellKnown == QLatin1String("searchfolder") ? node->graphId : QString();
    case SearchFilterRole:
        return node->filter;
    default:
        return {};
    }
}

}
