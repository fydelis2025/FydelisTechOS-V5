@echo off
rem FYDB Fase 3 Capacidade - build Windows (MinGW-w64 + NASM)
rem Pre-requisitos: NASM e MinGW-w64 (gcc) no PATH.
rem   NASM:  https://www.nasm.us  (instalador win64)
rem   MinGW: https://www.mingw-w64.org ou MSYS2 (pacman -S mingw-w64-x86_64-gcc)
rem Uso: build-windows.bat   (gera fydb_server.exe, fydb_cliente.exe, teste_fydb.exe)
setlocal
cd /d %~dp0

where nasm >nul 2>nul || (echo ERRO: nasm nao encontrado no PATH & exit /b 1)
where gcc >nul 2>nul || (echo ERRO: gcc MinGW nao encontrado no PATH & exit /b 1)

nasm -f win64 src\fydb.asm -o src\fydb.obj || exit /b 1
gcc -O2 -Wall -std=c11 src\fydb_server.c src\fs_posix.c src\fydperm.c src\fyd_journal.c src\fyd_capacidade.c src\fyd_senha.c src\fydb.obj -o fydb_server.exe -lws2_32 -lbcrypt || exit /b 1
gcc -O2 -Wall -std=c11 src\fydb_cliente.c -o fydb_cliente.exe -lws2_32 || exit /b 1
gcc -O2 -Wall -std=c11 testes\teste_fydb.c src\fs_posix.c src\fydperm.c src\fyd_journal.c src\fydb.obj -o teste_fydb.exe -lws2_32 || exit /b 1

echo.
echo Build Windows OK: fydb_server.exe fydb_cliente.exe teste_fydb.exe
echo Teste:  teste_fydb.exe
echo Server: fydb_server.exe banco.fydb 48291
echo GUI:    py gui\fydb_workbench.py   (Python 3 com Tkinter, incluso no instalador oficial)
echo Workbench 3.0: conecte em 127.0.0.1 porta 48291, depois crie banco/tabela/view
endlocal
