@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion
title FydelisTech OS - Criador de Estrutura Profissional

echo.
echo ============================================================
echo    FYDELISTECH OS - ESTRUTURA DE FUNDACAO (LONG-TERM)
echo ============================================================
echo.
echo Este script cria a arvore definitiva de diretorios do OS.
echo AVISO: Execute na PASTA RAIZ do repositorio!
echo.
pause

echo.
echo [1/6] Criando arquitetura e boot...
mkdir src\boot 2>nul
mkdir src\arch\x86_64\cpu 2>nul
mkdir src\arch\x86_64\mem 2>nul
mkdir src\arch\x86_64\include 2>nul

echo [2/6] Criando nucleo (kernel) e servicos nativos (core)...
mkdir src\kernel\include 2>nul
mkdir src\core\fydb 2>nul
mkdir src\core\fydai 2>nul
mkdir src\core\exec 2>nul
mkdir src\core\include 2>nul

echo [3/6] Criando barramentos, drivers e sistema de arquivos...
mkdir src\bus 2>nul
mkdir src\drivers\block 2>nul
mkdir src\drivers\char 2>nul
mkdir src\drivers\input 2>nul
mkdir src\drivers\video 2>nul
mkdir src\drivers\net 2>nul
mkdir src\drivers\sys 2>nul
mkdir src\fs 2>nul

echo [4/6] Criando seguranca, pentest, subsistema grafico e UI...
mkdir src\security\fyfire 2>nul
mkdir src\pentest 2>nul
mkdir src\graphics\gui 2>nul
mkdir src\graphics\fontes 2>nul
mkdir src\graphics\render 2>nul
mkdir src\ui\fydelterm 2>nul
mkdir src\ui\login 2>nul

echo [5/6] Criando aplicativos de usuario (user/apps)...
mkdir src\user\apps\fydnotes 2>nul
mkdir src\user\apps\fydexplorer 2>nul
mkdir src\user\apps\fydconfig 2>nul
mkdir src\user\apps\fyfire 2>nul
mkdir src\user\apps\fydai_monitor 2>nul
mkdir src\user\shell 2>nul

echo [6/6] Criando headers publicos, docs, scripts, testes e build...
mkdir include\kernel 2>nul
mkdir include\core 2>nul
mkdir include\drivers 2>nul
mkdir include\fs 2>nul
mkdir include\security 2>nul
mkdir include\graphics 2>nul
mkdir include\ui 2>nul
mkdir include\utils 2>nul

mkdir docs\arquitetura 2>nul
mkdir docs\referencia 2>nul
mkdir docs\notas 2>nul

mkdir scripts 2>nul
mkdir tests 2>nul
mkdir build 2>nul

echo.
echo ============================================================
echo    ESTRUTURA CRIADA COM SUCESSO!
echo ============================================================
echo.
echo   src\boot                 - Bootloaders MBR / UEFI
echo   src\arch\x86_64\*        - CPU, Paginacao e Assembly x86_64
echo   src\kernel               - Nucleo essencial (sched, irq, mm)
echo   src\core\*               - Servicos centrais (FYDB, FYDAI, exec)
echo   src\bus                  - Barramentos (PCI, USB)
echo   src\drivers\*            - Drivers isolados por classe
echo   src\fs                   - VFS, FAT32 e fyd_filetype
echo   src\security\fyfire      - Motor do firewall e regras
echo   src\pentest              - Modulos educativos / auditoria
echo   src\graphics\*           - Motor grafico, fontes e framebuffer
echo   src\ui\*                 - Compositor, FydelTerm e Login
echo   src\user\apps\*          - Apps nativos (Notes, Explorer, GUI)
echo   include\*                - Cabecalhos publicos por subsistema
echo   scripts\                 - Makefile, build e automacoes
echo   tests\                   - Testes de regressao e integridade
echo   docs\*                   - Documentacao tecnica e arquitetura
echo   build\                   - Objetos compilados (.o) e ISO
echo.
echo PROXIMO PASSO:
echo   1. Rode o git status para garantir working tree limpo.
echo   2. Execute o script de migracao dos arquivos existentes.
echo.
pause
endlocal
exit /b 0