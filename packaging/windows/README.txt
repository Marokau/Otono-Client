OTONO PRIVATE PORTABLE PREVIEW
==============================

1. Put a complete compatible v95 client installation in MapleStory\.
2. Run Setup-Assets.cmd once.
3. Run Start-Otono.cmd. It starts the bundled local server, waits for it, and
   launches Otono.exe.
4. Run Stop-Otono.cmd when finished to stop the bundled server.

The first server launch creates server\data\kinoko.db for local accounts and
characters. Back up that file if you want to preserve progress. Do not share it.

The package includes Amazon Corretto OpenJDK 21 and its license notices. It also
includes the Microsoft Visual C++ runtime files required by Otono.exe. It does
not include WZ archives or an existing server database.

The server listens only on local addresses by default. Edit config.lua only when
connecting this client to a different compatible server.
