# Playing the co-op test with a friend

This is an early test of Phantasy Star Online Episode I & II Plus as a PC game, for two players. There is no server on the
internet: your game talks straight to your friend's PC.

## Before you start

- A Windows 10 or 11 PC (64 bit) with a graphics card that runs Vulkan or DirectX 12, a controller, and about 5 GB free.
- **Your own disc image** of Phantasy Star Online Episode I & II Plus, USA, revision 2 (GPOE8P), as `.iso` or `.gcm`. Not
  changed in any way, so no Return to Ragol disc. Dolphin can make an `.iso` out of an `.rvz`: right-click, Convert File.
- The two of you will see each other's internet address. Only do this with someone you trust.

## Once

1. Unpack the whole folder somewhere, for example on your desktop. Do not start it from inside the zip.
2. Double-click **`2 Play.cmd`**. Windows may say that it does not know the program: More info, Run anyway.
3. Pick your disc image when it asks. It is read once, which takes a few minutes and makes a file of about 2 GB.
4. Close the game when the title screen shows.

## Each time

1. Be in a chat with your friend. They start first.
2. Double-click **`1 Link.cmd`**. After a few seconds it shows one long line of text. Send it to your friend, and to nobody
   else: it holds your internet address and half of the key.
3. Paste the line your friend sends you into the same window (right-click pastes) and press Enter.
4. Wait for `linked with`. Leave that window open for as long as you play.
5. Double-click **`2 Play.cmd`**. Choose ONLINE GAME, then SINGLE MODE, and make a new character the first time.
6. Pick the one server in the list. In the lobby, walk to the counter and choose Organize Team, Join a Team, and your
   friend's team. (That is the game's old name for a party.)

## If it does not work

- No `linked with` after a minute: close `1 Link.cmd` on both sides, start again and send each other the new lines. Old
  lines never work twice.
- Still nothing: the two home routers may not let a direct link through. Tell your friend; there is another way to try.
- The game stops or something looks wrong: send your friend the newest file in `userdata\logs`.

Your characters and settings are in the `userdata` folder here and nowhere else. To remove everything, delete the folder.

The programs are free software under the GNU GPL, version 3 or later (`LICENSE.txt`). Their source code is in the `source`
folder. There are no game files in here.
