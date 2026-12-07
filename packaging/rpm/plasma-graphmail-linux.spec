# SPDX-FileCopyrightText: 2026 plasma-graphmail-linux contributors
# SPDX-License-Identifier: GPL-3.0-or-later
# Build: rpmbuild -ba --define "_sourcedir $PWD" plasma-graphmail-linux.spec
# (with plasma-graphmail-linux-<version>.tar.gz next to it)

Name:           plasma-graphmail-linux
Version:        0.14.9
Release:        1%{?dist}
Summary:        Mail, calendar, contacts and tasks of Microsoft 365 for KDE Plasma
License:        GPL-3.0-or-later
URL:            https://github.com/nvaert1986/plasma-graphmail-linux
Source0:        %{url}/archive/refs/tags/v%{version}/%{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  extra-cmake-modules
BuildRequires:  gettext
BuildRequires:  plasma-graphcore-linux-devel >= 0.14.0
BuildRequires:  pkgconfig(libzstd)
BuildRequires:  cmake(Qt6Core)
BuildRequires:  cmake(Qt6Concurrent)
BuildRequires:  cmake(Qt6DBus)
BuildRequires:  cmake(Qt6Gui)
BuildRequires:  cmake(Qt6Network)
BuildRequires:  cmake(Qt6OpenGLWidgets)
BuildRequires:  cmake(Qt6PrintSupport)
BuildRequires:  cmake(Qt6Sql)
BuildRequires:  cmake(Qt6Test)
BuildRequires:  cmake(Qt6WebEngineWidgets)
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  cmake(KF6CalendarCore)
BuildRequires:  cmake(KF6Config)
BuildRequires:  cmake(KF6ConfigWidgets)
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KF6DBusAddons)
BuildRequires:  cmake(KF6Holidays)
BuildRequires:  cmake(KF6I18n)
BuildRequires:  cmake(KF6IconThemes)
BuildRequires:  cmake(KF6KIO)
BuildRequires:  cmake(KF6Notifications)
BuildRequires:  cmake(KF6NotifyConfig)
BuildRequires:  cmake(KF6Parts)
BuildRequires:  cmake(KF6Sonnet)
BuildRequires:  cmake(KF6TextEmoticonsWidgets)
BuildRequires:  cmake(KF6WidgetsAddons)
BuildRequires:  cmake(KF6XmlGui)
BuildRequires:  cmake(KPim6Libkleo)
BuildRequires:  cmake(KF6Mime)
BuildRequires:  cmake(KPim6MimeTreeParserWidgets)
BuildRequires:  cmake(KPim6TextEdit)
BuildRequires:  cmake(KPim6Tnef)
BuildRequires:  cmake(Plasma)
# Needed by the CMake config of mimetreeparser, which mimetreeparser-devel does not pull in itself
BuildRequires:  cmake(KPim6Mbox)
BuildRequires:  cmake(KF6SyntaxHighlighting)

# The library comes with rpm's automatic requires. The account service the sign-in goes through:
Requires:       plasma-graphcore-linux >= 0.14.0
# Loaded at run time, so rpm cannot find them by itself: the QML modules of the tray applet
# (plasma-workspace has org.kde.plasma.workspace.dbus and pulls in libplasma, which has org.kde.plasma.plasmoid)
Requires:       kf6-kcmutils
Requires:       kf6-kirigami
Requires:       plasma-workspace
Requires:       qt6-qtdeclarative
# The SQLite driver of the local cache is part of qt6-qtbase
Requires:       qt6-qtbase
# Spell checking in the composer: Sonnet's hunspell plugin and the Dutch and English dictionaries
Recommends:     kf6-sonnet-hunspell
Recommends:     hunspell-nl
Recommends:     hunspell-en-US
# Previews of PDF and Office attachments: Okular's part, and LibreOffice for the conversion
Recommends:     okular
Recommends:     libreoffice-writer


# Built against the versions installed now, so they become the minimum: a system that was not
# updated first (dnf install ./file.rpm keeps what is "good enough") otherwise fails at run time with
# "undefined symbol" (0.14.0-1)
%{lua:
for name in ("qt6-qtbase qt6-qtdeclarative qt6-qtwebengine kf6-kconfig kf6-kconfigwidgets kf6-kcoreaddons kf6-kdbusaddons kf6-ki18n kf6-kiconthemes kf6-kio-core kf6-knotifications kf6-knotifyconfig kf6-kparts kf6-kwidgetsaddons kf6-kxmlgui kf6-kcalendarcore kf6-kholidays kf6-kmime ktextaddons-qt6 mimetreeparser kpimtextedit ktnef libkleo libplasma"):gmatch("%S+") do
  local v = rpm.expand("%(rpm -q --qf '%%{version}' " .. name .. " 2>/dev/null)")
  if v ~= "" and not v:find("not installed") then
    print("Requires: " .. name .. rpm.expand("%{?_isa}") .. " >= " .. v .. "\n")
  end
end
}

%description
A native client for Exchange Online mailboxes through Microsoft Graph: mail,
calendar, contacts and Microsoft To Do tasks, shared mailboxes and calendars,
a local cache with full-text search, a system tray applet with the unread
count and the reminders that are due, and a KRunner search of your mail. The
sign-in comes from the account service of plasma-graphcore-linux. Not
affiliated with Microsoft.

%prep
%autosetup -p1

%build
%cmake -DBUILD_TESTING=OFF
%cmake_build

%install
%cmake_install
%find_lang %{name}
%find_lang plasma_applet_io.github.nvaert1986.graphmail.tray

%files -f %{name}.lang -f plasma_applet_io.github.nvaert1986.graphmail.tray.lang
%license LICENSES/GPL-3.0-or-later.txt
%doc README.md CHANGELOG.md
%{_bindir}/graphmailctl
%{_bindir}/graphmaild
%{_bindir}/plasma-graphmail-linux
%{_datadir}/applications/io.github.nvaert1986.graphmail.desktop
%{_datadir}/dbus-1/services/io.github.nvaert1986.GraphMail.service
%{_datadir}/icons/hicolor/scalable/apps/io.github.nvaert1986.graphmail.svg
%{_datadir}/knotifications6/plasma-graphmail-linux.notifyrc
%{_datadir}/krunner/dbusplugins/io.github.nvaert1986.graphmail-runner.desktop
%{_datadir}/mime/packages/io.github.nvaert1986.graphmail-mime.xml
%{_datadir}/plasma/plasmoids/io.github.nvaert1986.graphmail.tray/
%{_userunitdir}/plasma-graphmail-linux.service

%changelog
* Mon Dec 07 2026 nvaert1986 <25772781+nvaert1986@users.noreply.github.com> - 0.14.9-1
- Edit Original in Reply and Forward; invitations show the day around the meeting and
  what it overlaps; list levels in the composer work, also with Tab and Shift+Tab

* Wed Dec 02 2026 nvaert1986 <25772781+nvaert1986@users.noreply.github.com> - 0.14.8-1
- Folder moves show at once; changes sent in batches with a progress bar; totals follow
  moves; many recipients collapse to one line with "+ N more"

* Tue Dec 01 2026 nvaert1986 <25772781+nvaert1986@users.noreply.github.com> - 0.14.7-1
- Filtered lists keep a message that was read; filters follow the scope and the folder
  clicked; Reapply and clear buttons; Ctrl+Z undoes Mark as Read/Unread

* Mon Nov 30 2026 nvaert1986 <25772781+nvaert1986@users.noreply.github.com> - 0.14.6-1
- Attachments of appointments; folders moved by dragging; invitations no longer shown as
  normal mail; mail no longer dropped into a parent folder; month picker drag fix

* Tue Nov 24 2026 nvaert1986 <25772781+nvaert1986@users.noreply.github.com> - 0.14.5-1
- Calendar: appointments dragged to another time, day or length; quick changes of one event
  no longer come back as changed elsewhere; fixes for Send, the left bar, Mark as Read, typing

* Mon Nov 23 2026 nvaert1986 <25772781+nvaert1986@users.noreply.github.com> - 0.14.4-1
- Search: every word a prefix, Microsoft 365's hits for mail not stored locally, Best Match First;
  spelling language box with automatic detection; colleagues' calendars and free/busy refreshed

* Thu Nov 19 2026 nvaert1986 <25772781+nvaert1986@users.noreply.github.com> - 0.14.3-1
- Reply, Reply All, Forward and More buttons in the reading pane; quick buttons on a hovered mail
  (read/unread, delete, archive, flag; the gear chooses); a sent draft no longer shows its old body

* Thu Nov 19 2026 nvaert1986 <25772781+nvaert1986@users.noreply.github.com> - 0.14.2-1
- Read and unread clearly apart in dark schemes, flagged mails in yellow, links in calendar
  items open, signatures keep their font size, side-bar labels never cut

* Wed Nov 18 2026 nvaert1986 <25772781+nvaert1986@users.noreply.github.com> - 0.14.1-1
- Mails drawn without the graphics card by default (a driver crash on hybrid laptops); the
  layout stays usable in narrow windows; a clear update-check message while releases are private

* Wed Nov 18 2026 nvaert1986 <25772781+nvaert1986@users.noreply.github.com> - 0.14.0-2
- Require at least the Qt and KDE library versions the package was built against: on a
  system that was not updated first it failed with "undefined symbol"

* Tue Nov 17 2026 nvaert1986 <25772781+nvaert1986@users.noreply.github.com> - 0.14.0-1
- First packaged release: mail, calendar, contacts and tasks of Exchange Online, the tray
  applet, KRunner search, the sign-in through the account service of plasma-graphcore-linux
