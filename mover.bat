@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion
title FydelisTech OS - Mover Arquivos para Nova Estrutura

echo.
echo ============================================================
echo    MOVER ARQUIVOS - REESTRUTURACAO FYDELIS TECH OS
echo ============================================================
echo.
echo AVISO IMPORTANTE:
echo   Faca backup do repositorio ou commite antes de executar.
echo   Este script COPIA os arquivos; nao apaga a arvore antiga.
echo.
pause

echo.
echo [1/10] Boot -> src\boot\
if exist "boot\" (
    xcopy "boot\*" "src\boot\" /E /I /Y >nul
    echo        OK - boot\ copiado para src\boot\
) else (
    echo        Pulado - boot\ nao encontrado
)

echo [2/10] Kernel -> src\kernel\ e src\core\exec\
if exist "kernel\" (
    xcopy "kernel\*" "src\kernel\" /E /I /Y >nul
    if exist "src\kernel\exec.c" (
        copy /Y "src\kernel\exec.c" "src\core\exec\exec.c" >nul
    )
    echo        OK - kernel\ copiado para src\kernel\
) else (
    echo        Pulado - kernel\ nao encontrado
)

echo [3/10] Drivers -> src\drivers\
if exist "drivers\" (
    xcopy "drivers\*" "src\drivers\" /E /I /Y >nul
    echo        OK - drivers\ copiado para src\drivers\
) else (
    echo        Pulado - drivers\ nao encontrado
)

echo [4/10] Grafico (legado) -> src\graphics\
if exist "grafico\" (
    xcopy "grafico\*" "src\graphics\" /E /I /Y >nul
    echo        OK - grafico\ copiado para src\graphics\
) else (
    echo        Pulado - grafico\ nao encontrado
)

echo [5/10] Apps (legado) -> src\user\apps\
if exist "apps\" (
    xcopy "apps\*" "src\user\apps\" /E /I /Y >nul
    echo        OK - apps\ copiado para src\user\apps\
) else (
    echo        Pulado - apps\ nao encontrado
)

echo [6/10] Modulos (legado) -> src\core\
if exist "modulos\" (
    xcopy "modulos\*" "src\core\" /E /I /Y >nul
    echo        OK - modulos\ copiado para src\core\
) else (
    echo        Pulado - modulos\ nao encontrado
)

echo [7/10] System (legado) -> src\core\
if exist "system\" (
    xcopy "system\*" "src\core\" /E /I /Y >nul
    echo        OK - system\ copiado para src\core\
) else (
    echo        Pulado - system\ nao encontrado
)

echo [8/10] Seguranca (legado) -> src\security\ e src\core\fydb\
if exist "seguranca\" (
    xcopy "seguranca\*" "src\security\" /E /I /Y >nul
    if exist "src\security\fydb.c" (
        copy /Y "src\security\fydb.c" "src\core\fydb\fydb.c" >nul
    )
    if exist "src\security\fyfire.c" (
        copy /Y "src\security\fyfire.c" "src\security\fyfire\fyfire.c" >nul
    )
    if exist "src\security\fyfire_asm.asm" (
        copy /Y "src\security\fyfire_asm.asm" "src\security\fyfire\fyfire_asm.asm" >nul
    )
    echo        OK - seguranca\ copiado para src\security\
) else (
    echo        Pulado - seguranca\ nao encontrado
)

echo [9/10] Pentest e Virtual -> src\pentest\ e src\virtual\
if exist "pentest\" (
    xcopy "pentest\*" "src\pentest\" /E /I /Y >nul
    echo        OK - pentest\ copiado para src\pentest\
) else (
    echo        Pulado - pentest\ nao encontrado
)
if exist "virtual\" (
    xcopy "virtual\*" "src\virtual\" /E /I /Y >nul
    echo        OK - virtual\ copiado para src\virtual\
) else (
    echo        Pulado - virtual\ nao encontrado
)

echo [10/10] User (legado) -> src\user\
if exist "user\" (
    xcopy "user\*" "src\user\" /E /I /Y >nul
    echo         OK - user\ copiado para src\user\
) else (
    echo         Pulado - user\ nao encontrado
)

echo.
echo ============================================================
echo   COPIA CONCLUIDA!
echo   Revise os arquivos em src\ e ajuste os #include antes de
echo   remover as pastas antigas.
echo ============================================================
echo.
pause
endlocal
exit /b 0