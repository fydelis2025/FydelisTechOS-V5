# FYDB Fase 3 Capacidade — build Linux (nasm + gcc)
#   make          compila server, cliente e testes
#   make teste    roda os testes automatizados
#   make server   sobe o servidor (banco.fydb, porta 48291)
#   make workbench abre a interface gráfica (precisa do server rodando)
CC      ?= gcc
NASM    ?= nasm
CFLAGS  ?= -O2 -Wall -Wextra -std=c11 -D_POSIX_C_SOURCE=200809L
LDLIBS  := -lpthread

all: fydb_server fydb_cliente teste_fydb teste_capacidade

src/fydb.o: src/fydb.asm
	$(NASM) -f elf64 $< -o $@

fydb_server: src/fydb_server.c src/fs_posix.c src/fydperm.c src/fyd_journal.c src/fyd_capacidade.c src/fyd_senha.c src/fydb.o
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

fydb_cliente: src/fydb_cliente.c
	$(CC) $(CFLAGS) $< -o $@ $(LDLIBS)

teste_fydb: testes/teste_fydb.c src/fs_posix.c src/fydperm.c src/fyd_journal.c src/fydb.o
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

teste_capacidade: testes/teste_capacidade.c src/fs_posix.c src/fydperm.c src/fyd_journal.c src/fyd_capacidade.c src/fyd_senha.c src/fydb.o
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

teste: teste_fydb teste_capacidade fydb_server
	./teste_fydb
	./teste_capacidade
	python3 testes/teste_workbench.py
	python3 testes/teste_capacidade.py

server: fydb_server
	./fydb_server banco.fydb 48291

workbench:
	python3 gui/fydb_workbench.py

limpar:
	rm -f src/fydb.o fydb_server fydb_cliente teste_fydb teste_capacidade teste_banco.fydb*

.PHONY: all teste server workbench limpar
