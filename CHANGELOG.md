# Changelog

All notable changes to Graph Mail (plasma-graphmail-linux). The suite's apps share major.minor
(0.14 with plasma-graphcore-linux 0.14); the third number counts fixes. Fixes for a series go on its
branch (`0.14`).

## 0.14.9 (2026-12-07)

**Added**
- Edit Original in Reply and Forward, as in Outlook: the original message moves into your text, so you can
  change or shorten it. It asks first, because a complex layout (tables, colours, fonts) can change; by
  default the original stays under your text as it is.
- An invitation shows your own calendar around the meeting's time under its meeting bar, as in Outlook,
  with the meeting highlighted, and the bar says what it overlaps ("Overlaps with: Planning"). A click on
  an appointment opens it; a click elsewhere opens the calendar on that day.

**Fixed**
- Increase List Level and Decrease List Level stayed greyed out in every list while writing a message, and
  Tab typed a tab in a list item. The buttons now follow the cursor, and Tab and Shift+Tab raise and lower
  the level of a list item, as in Outlook. In plain text the formatting buttons are now off.

## 0.14.8 (2026-12-02)

**Added**
- A mail to many people no longer fills the top of the reading pane with its recipients: To and
  Cc show one line each with the names that fit and "+ 36 more", as in Outlook (the address of a
  name shows on hover). The link shows everyone with their address, "Show less" folds it again.
- A progress bar in the status bar while changes (moves, deletes, read marks) are on their way to
  Microsoft 365: "Sending changes: 12 of 50". Moving a folder says so in the status bar at once.

**Fixed**
- A folder moved to another folder (by dragging or Move Folder) stayed where it was in the folder
  pane until something else in the folder list changed, often 20 to 30 seconds or longer. The
  folder pane now follows as soon as Microsoft 365 has moved it, within a second, also while many mails
  are being moved (Microsoft 365's folder list can lag behind then). Renaming and deleting a folder
  show at once the same way, and they go before a big batch of mail changes that is still on its way.
- Moving many mails was slow to reach Microsoft 365 (about 4 a second, so Outlook on the web and
  other devices saw a big move trickle in). Changes now go up to 20 at a time in one request,
  one right after the other: 318 mails reached Microsoft 365 in 26 seconds instead of 80.
- A folder's total count (Show Total Count) only followed a move after the next sync of the folder
  list; it now follows at once.

## 0.14.7 (2026-12-01)

**Added**
- Ctrl+Z (Undo) also undoes Mark as Read and Mark as Unread, including the automatic mark as
  read when a message is shown.
- Search and filters: a Reapply button on the results bar runs them again (messages that no
  longer match leave the list), and a clear button beside Filters takes all filters off while any
  is on.

**Fixed**
- A message read in a filtered list (Unread) left the list at once; the next one was selected and,
  2 seconds later, marked as read and gone too. As in Outlook, a message the list showed now stays
  in it (shown as read) until the search runs again, moves to another folder or is deleted.
- Changing the search scope (Current Folder, Current Mailbox, All Mailboxes) with only filters on
  did not apply the filters to the new scope.
- Another folder clicked while filters were on showed the folder unfiltered, while the Filters
  button still said they were on. The filters now apply to the folder clicked; the scope list
  shows Current Folder until the filters are cleared, and the chosen scope is kept for later.

## 0.14.6 (2026-11-30)

**Added**
- Attachments of appointments, as in Outlook: a paperclip in front of the title in the calendar
  views, and the attachments listed in the appointment's window (above the text), to open, preview
  or save (also into OneDrive or SharePoint, and Save All). An attached Outlook item opens in the
  mail viewer, an .ics file with Add to Calendar. A link to a file in OneDrive or SharePoint is
  listed but has no content to download; the message says to follow it in Outlook on the web.
  Adding attachments to an appointment is not possible yet.
- Folders can be moved by dragging, as in Outlook: onto another folder to move it inside, or onto
  the mailbox's name to make it a top-level folder. Like Move Folder, within one mailbox only, and
  Outlook's own folders (Inbox, Sent Items, ...) keep their place.

**Fixed**
- Dragging over days in the calendar's month picker that started or ended on a grey day of the
  month before or after made the picker race through the months. The picker now stays on its month
  while the mouse button is down.
- Some invitations showed as normal mail, without the meeting bar (Accept, Tentative, Decline):
  the cache kept the kind of message it saw first and never asked again, and mail cached before
  2026-11-11 had no kind at all. The daemon now checks the kinds of all cached mail once (a light
  listing of ids), then the last week's mail every 6 hours; opening a message also brings its
  kind. When the meeting of an invitation cannot be loaded, the bar says so (with Try Again)
  instead of leaving the invitation looking like normal mail, and the log has the reason.
- Dropping mail on the line between two folders moved it into their parent folder (from the Inbox
  onto the line between two of its subfolders: nothing seemed to happen). Mail now drops onto the
  folder under the mouse only, and the line between folders no longer appears.

## 0.14.5 (2026-11-24)

**Added**
- Appointments can be dragged in the calendar, as in Outlook: to another time or day in the day and
  week views, to another day in the month view, into the all-day strip and out of it; their top or
  bottom edge (the right edge of an all-day one) makes them longer or shorter, in half hours. Esc
  puts it back. A meeting you organised asks before the attendees get the update; someone else's
  meeting and read-only calendars do not move, and a recurring appointment moves only the one
  occurrence.

**Fixed**
- Changing an event's time again shortly after a change (or after creating it) showed "Changed
  elsewhere too" and put the old time back: Microsoft 365 answers in UTC what was sent in the local
  time zone, and the same moment written in two zones counted as changed elsewhere. Times are now
  compared as moments.
- Several quick changes of one event went to Microsoft 365 side by side, each on the event's old
  version, and one of them could still come back as "Changed elsewhere too". Changes of one event
  now go one at a time, each onto the version the one before made. While they wait, a sync keeps
  them on top of what Microsoft 365 has so far, so the event no longer steps back through the
  earlier times, and a dropped appointment stays where it was dropped.
- An appointment deleted while moves of it still waited could come back and then not be moved
  (Microsoft 365 had it in Deleted Items and refused every move, and each refusal put it back).
  A delete now takes the waiting moves along, a sync does not bring back an appointment that is
  being deleted, and an appointment Microsoft 365 no longer has in a calendar leaves the calendar
  here too. A move right after creating an appointment now reaches it as well.
- Send asked its questions twice: "This message has no subject" and "Forgot an Attachment?" came
  twice, and again when a message with OneDrive or SharePoint links was sent after their upload.
  They are asked once per Send now.
- The buttons in the left bar were each as wide as their own label, against the left edge, so their
  icons did not line up with each other or with the account picture above them (clearest in Dutch).
  They now fill the bar, centred in one column.
- Mark as Read in the toolbar and in the right-click menu stayed as it was when a selected message
  became read (after the reading pane's few seconds, or elsewhere) until another message was
  selected. It now follows the message.
- Typing on a selected time in the calendar opened the new event with the first letter selected,
  so the second letter replaced it ("Test" became "est"). Typing now goes on after it.

## 0.14.4 (2026-11-23)

**Added**
- A spelling language box on the composer's formatting row. **Automatic** (the default) follows the
  language you write in, also when KDE's own language detection is off; a language picked by hand
  stays for that mail. The choice is remembered per sending mailbox.
- Search: **Best Match First** in the search's Filters menu: mail with the words in the subject or
  sender comes before mail that only mentions them. Off: the newest mail first, as before.
- The packages recommend KDE's hunspell spell-check plugin and the Dutch and English dictionaries;
  without a dictionary the language box says what to install.

**Fixed**
- Search matched only the last word as the start of a word, every earlier word had to be complete:
  "fact jans" found nothing. Every word now matches as the start of a word ("factuur Jansen"); put a
  word in quotes to match it whole.
- Search lists Microsoft 365's hits for mail that is not stored on this computer (older mail, a
  folder still copying) instead of leaving them out.
- The free/busy times of colleagues who did not share their calendar were only fetched again when
  the calendar was redrawn, at most every ten minutes, and never by Sync: Sync now fetches them, and
  an open calendar window asks again every five minutes. When Microsoft 365 cannot be reached, the
  times shown stay.
- A colleague's calendar added as a calendar of its own (shared with you, without their mail)
  could show nothing new after it was first copied, also not after Sync: it is now read whole on
  Sync and every quarter of an hour, besides the quick check for changes.
- Typing a font name in the composer's font box with text selected replaced the text from the second
  letter on: every letter was applied as a font and put the cursor back in the text. The box now
  keeps the cursor while you type and applies the font on Enter or a pick from its list.

## 0.14.3 (2026-11-19)

**Added**
- Reply, Reply All and Forward buttons at the top of the reading pane, as in Outlook, with a "…"
  button for the rest of the message menu. In a narrow reading pane they show only their icons.
- Quick buttons on the mail under the mouse in the message list: Mark as Read or Unread, Delete and
  Flag by default; the gear button chooses which ones (Archive too).

**Fixed**
- A sent message, and a reply or forward quoting it, could show an older version of its text: the
  body of the draft as it was at an autosave (for example cut off right after a path such as `C:\`
  that was still being typed). The body of a draft is now fetched again after every change and after
  sending, and so is the body of any message whose preview changed. A message cached with an old
  body before 0.14.3 keeps that copy; the version on the server and in the recipients' mailboxes
  was always complete.

## 0.14.2 (2026-11-19)

**Fixed**
- Read and unread mail are clearly apart, also in dark colour schemes, as in Outlook: read mail's
  sender and subject in a softer colour, a wider unread bar, and in a dark scheme the unread subject
  in a lighter accent colour (in a dark theme the difference was hard to see).
- Flagged mails have a light yellow row in the message list, as in Outlook (a dark yellow in dark
  colour schemes).
- Links in calendar items open: Ctrl+click (a plain click when the item cannot be edited), through
  Graph Mail's own link handling (Teams join, synced SharePoint/OneDrive copy, browser); web
  addresses in plain-text descriptions are links now.
- A signature keeps its font size in a new message (a size changed from 11 to 12 came back as 11).
  Existing signatures: open Settings > Signatures once and press OK.
- The labels in the left bar are never cut off ("Contactpersonen" in Dutch).

## 0.14.1 (2026-11-18)

**Fixed**
- Mails are drawn without the graphics card by default (Settings > Hardware Acceleration for Mail):
  the graphics driver crashed on some laptops with Intel and NVIDIA graphics.
- Narrow windows stay usable: a short date in the reading pane, a wrapping sender, minimum widths
  for the folders and the message list.
- Settings > Updates explains that the releases are not public yet.

## 0.14.0 (2026-11-17)

First release with packages (Debian 13, Fedora, Arch). Accounts under System Settings > Microsoft
365 Accounts, the system's proxy, no background downloads on metered connections, clear error
messages, people search and photos from plasma-graphcore-linux. Needs plasma-graphcore-linux 0.14.
