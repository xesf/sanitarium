Sanitarium for macOS 11 and later (Apple and Intel Macs)

You need your own copy of the game, for example the GOG release.

1. Create this folder in your home folder:
       Library/Application Support/Sanitarium/data
   (in the Finder: Go > Go to Folder, then ~/Library/Application Support)
2. Copy the game's files into it: RES.*, SCN.*, SNTRM.DAT, vids.cap, and
   the Music and Vids folders.
3. Move Sanitarium.app to your Applications folder.
4. The app is not signed with an Apple developer account, so macOS blocks
   it the first time. In Terminal, run:
       xattr -dr com.apple.quarantine /Applications/Sanitarium.app
5. Open Sanitarium.

A "data" folder next to Sanitarium.app also works.

Help and source code: https://github.com/xesf/sanitarium
