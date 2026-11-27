@echo off
rem Compile la sonde FIDO2 hmac-secret (Windows, API WebAuthn). Necessite Visual Studio (C++) et le SDK Windows.
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0"
cl /nologo /W3 /O2 fido_probe.c /link webauthn.lib bcrypt.lib user32.lib /OUT:fido_probe.exe
