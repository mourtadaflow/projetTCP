@echo off
REM Script de compilation pour Windows
REM Utilise MinGW (gcc) ou Visual Studio (cl)

echo ============================================
echo   Compilation de l'application TCP
echo ============================================
echo.

REM Essaie d'abord avec gcc (MinGW)
where gcc >nul 2>&1
if %ERRORLEVEL% EQU 0 (
    echo Compilation avec GCC (MinGW)...
    echo.
    
    echo [1/2] Compilation du serveur...
    gcc -Wall -Wextra -o server.exe server.c -lws2_32
    if %ERRORLEVEL% NEQ 0 (
        echo ERREUR: Compilation du serveur echouee!
        pause
        exit /b 1
    )
    echo       server.exe cree avec succes!
    
    echo [2/2] Compilation du client...
    gcc -Wall -Wextra -o client.exe client.c -lws2_32
    if %ERRORLEVEL% NEQ 0 (
        echo ERREUR: Compilation du client echouee!
        pause
        exit /b 1
    )
    echo       client.exe cree avec succes!
    
    echo.
    echo ============================================
    echo   Compilation terminee avec succes!
    echo ============================================
    echo.
    echo Pour demarrer le serveur: server.exe
    echo Pour demarrer le client:  client.exe
    echo.
    pause
    exit /b 0
)

REM Essaie avec cl (Visual Studio)
where cl >nul 2>&1
if %ERRORLEVEL% EQU 0 (
    echo Compilation avec Visual Studio (cl)...
    echo.
    
    echo [1/2] Compilation du serveur...
    cl /W4 /Fe:server.exe server.c ws2_32.lib
    if %ERRORLEVEL% NEQ 0 (
        echo ERREUR: Compilation du serveur echouee!
        pause
        exit /b 1
    )
    
    echo [2/2] Compilation du client...
    cl /W4 /Fe:client.exe client.c ws2_32.lib
    if %ERRORLEVEL% NEQ 0 (
        echo ERREUR: Compilation du client echouee!
        pause
        exit /b 1
    )
    
    echo.
    echo ============================================
    echo   Compilation terminee avec succes!
    echo ============================================
    echo.
    pause
    exit /b 0
)

echo ERREUR: Aucun compilateur C trouve!
echo.
echo Veuillez installer l'un des compilateurs suivants:
echo   - MinGW-w64: https://www.mingw-w64.org/
echo   - Visual Studio Build Tools
echo.
pause
exit /b 1

