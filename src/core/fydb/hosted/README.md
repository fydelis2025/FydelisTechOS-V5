# FYDB Fase 3 — Capacidade + usuários do FydelisTechOS

Autor: **Adiel Santos Fontes** · Muse coautor, ao lado dele.
Assinatura `fyd_` preservada. Logo e cores do FydelisTechOS.

Esta é a versão do FYDB que vai para o **FydelisTechOS**: além de guardar
muito mais, ela já cria **login e senha** do sistema.

## Quanto armazena agora

| Antes (Fase 2) | Agora (Fase 3) |
| --- | --- |
| Tabela: 4.096 registros x 512 bytes, cerca de **2 MB** | Tabela padrão: **1.000.000 de registros** |
| Arquivo pré-alocado cheio de vazio | Arquivo **nasce com 128 bytes** e cresce só com o uso |
| Registro máximo de 512 bytes | Registro variável até **1 MiB** codificado |
| Sem anexo | Anexo (arquivo/imagem) até **32 MiB** em área separada, com CRC |
| Busca varrendo tudo | **Índice** por chave primária e por campo buscado |

No desenho, a capacidade por tabela pode ir até **100.000.000 de
registros** (comando `TABELA_CAPACIDADE`). O limite real passa a ser o
disco e o sistema de arquivos da máquina — não há promessa de GB
ilimitado. No teste de carga desta fase: **100.002 registros em 6,55 MB**,
inseridos em lote em **0,75 s**; busca indexada de um cliente único em
**0,000001 s** contra **0,0877 s** varrendo tudo.

## Como rodar (um comando só)

```bash
cd fydb-fase3-capacidade
./iniciar-fydb.sh
```

O script compila se precisar, sobe `./fydb_server banco.fydb 48291`,
espera responder `fase=3`, abre o **FYDB Workbench 3.0** e, ao fechar a
tela, para só o servidor que ele mesmo iniciou.

Manual, se preferir:

```bash
make
./fydb_server banco.fydb 48291
python3 gui/fydb_workbench.py
```

## Atualizar sem perder o banco (Fase 2 para Fase 3)

1. Pare o servidor antigo (Ctrl+C no terminal dele ou `kill` do pid).
2. Extraia o zip novo numa pasta nova. **Não apague a pasta antiga.**
3. Copie da pasta antiga para a nova: `banco.fydb` e a pasta
   `fydb_dados/` inteira (é lá que ficam `fydelistech/clientes` e as
   outras tabelas). Os arquivos `banco.fydb.catalogo.fydb`,
   `banco.fydb.auditoria.fydb` e `banco.fydb.cve.fydb`, se existirem,
   também vão junto.
4. Rode `./iniciar-fydb.sh` na pasta nova.

Na primeira abertura de cada tabela antiga, a migração é automática e
segura: guarda backup `<tabela>.fase2.bak`, escreve o formato novo ao
lado, confere contagem e checksum, deixa o relatório
`<tabela>.migracao.txt` e só então troca o arquivo. Se algo falhar, o
arquivo antigo continua intacto. O banco `fydelistech` e a tabela
`clientes` abrem iguais, com os mesmos registros.

Se a tabela antiga tinha coluna `senha` em texto puro, a migração
transforma cada senha em hash forte, importa o usuário para a tabela de
usuários do sistema e marca **trocar a senha no primeiro login**. A senha
antiga não aparece em relatório, tela, log nem auditoria.

## Usuários e login do FydelisTechOS

- Onde fica: `fydb_dados/sistema__usuarios.fydb`, tabela interna do FYDB
  (login, uid, gid, papel, hash, tentativas, bloqueio, troca de senha).
- Senha só como **hash PBKDF2-HMAC-SHA256 com salt aleatório de 16 bytes
  e 210.000 iterações**. Nunca em texto puro, nunca em log/auditoria,
  nunca mostrada na tela (só `********`).
- Papéis: `admin` (uid 0, ligado ao fydperm) e `usuario` (uid a partir
  de 1000, gid igual ao uid).
- **Primeiro login da instalação:** com a tabela de usuários vazia, o
  primeiro usuário criado é livre — crie o administrador na aba
  **Usuários** do Workbench. Depois disso, só administrador logado cria
  usuários, redefine senha e desbloqueia.
- **Bloqueio:** 5 senhas erradas seguidas bloqueiam o login por 5
  minutos; a auditoria registra criação, login, falha, bloqueio, troca e
  desbloqueio — sem senha e sem hash.
- **Recuperar acesso sem apagar banco:** com acesso local à máquina,

  ```bash
  ./fydb_server banco.fydb 48291 --recuperar-admin <login>
  ```

  A senha nova é digitada no terminal (oculta no Linux), o usuário vira
  admin, o bloqueio limpa, a troca de senha fica marcada e o banco
  inteiro continua no lugar.

No Workbench, a aba **Usuários** cria usuário, testa login, troca senha
e desbloqueia. O log da tela mascara qualquer comando com senha.

## Capacidade no Workbench

- Navegador mostra `clientes (2/1000000)`; a aba Dados mostra registros
  usados/capacidade, percentual, tamanho do arquivo e dos anexos, com
  aviso amarelo acima de 80% e vermelho acima de 95%.
- Criar tabela pergunta o tamanho em linguagem simples: pequena (10 mil),
  média (100 mil) ou grande (1 milhão, padrão). O arquivo só cresce
  conforme usa.
- Botões novos: **Backup da tabela** (com manifesto e CRC verificados),
  **Restaurar backup** (guarda cópia `.antes-restaurar`), **Compactar**
  (remove versões antigas/removidas), **Anexar arquivo** e **Baixar
  anexo** (até 32 MiB, CRC conferido na leitura).

## Formato novo, em resumo

- Tabela `FYDBT4`: cabeçalho de 128 bytes com capacidade e CRC; registros
  variáveis anexados, cada um com id, tamanho, CRC32 e byte de
  confirmação. Atualizar anexa versão nova; remover anexa marca de
  remoção; compactar reescreve só os vivos.
- **Journal por operação:** antes de gravar, um journal pequeno guarda
  onde a escrita vai; se cair no meio, a abertura desfaz só a cauda
  incompleta e mantém tudo que estava confirmado. Lote é atômico.
- **Índice:** hash em memória por id e por campo buscado; retrato `.idx`
  acelera a abertura e, se corromper, é ignorado e reconstruído sem
  perder dados (`INDICE_RECONSTRUIR`).
- **Blob:** arquivo `<tabela>.blob` separado; o registro guarda só a
  referência com tamanho e CRC32.
- Banco principal `principal.registros`, catálogo, auditoria e CVE
  continuam no núcleo Assembly original, com os comandos legados iguais.

## Comandos novos do servidor

```text
CAPACIDADE banco [tabela]
TABELA_CAPACIDADE banco tabela nova_capacidade
TABELA_BACKUP banco tabela nome        TABELA_RESTAURAR banco tabela nome
TABELA_COMPACTAR banco tabela          INDICE_RECONSTRUIR banco tabela
REGISTRO_BUSCAR_CAMPO banco tabela campo valor
BLOB_GRAVAR banco tabela id coluna base64
BLOB_LER banco tabela id coluna
USUARIO_CRIAR login senha papel        USUARIO_LOGIN login senha
USUARIO_LISTAR                         USUARIO_QUEM
USUARIO_SENHA_TROCAR login atual nova  USUARIO_REDEFINIR login nova
USUARIO_DESBLOQUEAR login
```

Senha em comando vai percent-encoded e nunca volta na resposta.

## Segurança honesta

O servidor continua escutando **só em 127.0.0.1**. O login de usuário
protege o sistema e o Workbench local, mas o transporte ainda não tem
TLS nem autenticação de rede: **não exponha a porta 48291 na rede** até
a fase de transporte seguro. A regra do Guard liberando 48291 só para a
rede interna continua valendo como limite, mas o servidor em si só aceita
localhost nesta fase.

## Windows

`build-windows.bat` compila servidor, cliente e testes com MinGW + NASM,
incluindo os módulos novos. O binário Windows **não foi compilado nem
testado** na máquina Linux de desenvolvimento; a prova começa por
`teste_fydb.exe`, depois `teste_capacidade.exe`, servidor e Workbench.
Na recuperação de admin no Windows, a senha ainda aparece ao digitar —
use só em máquina sua, sem ninguém olhando.

## Testes

```bash
make teste
```

Roda os 41 testes do núcleo Assembly, a carga/índice/queda/backup/blob/
senha em C, a integração Workbench e a integração Fase 3 (migração com
senha antiga, login, bloqueio, troca, recuperação de admin, auditoria
sem segredo). Detalhes e números em `TESTES.md`.
