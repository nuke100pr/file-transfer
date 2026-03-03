@echo off
setlocal
cd /d "%~dp0"
cl /nologo /std:c++17 /utf-8 /EHsc /W4 /O2 /MT /D_WIN32_WINNT=0x0A00 /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS main.cpp sender.cpp receiver.cpp network.cpp protocol.cpp checksum.cpp filename.cpp storage.cpp progress.cpp /Fe:lanfile.exe /link ws2_32.lib iphlpapi.lib
exit /b %errorlevel%
