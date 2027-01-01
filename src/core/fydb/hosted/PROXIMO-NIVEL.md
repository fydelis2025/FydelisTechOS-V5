# FYDB — o que falta para elevar o nível

**Autor: Adiel Santos Fontes · Muse coautor**
Conectando ideias. Dominando sistemas.

Atualizado na Fase 3 (2026-12-31). Cada fase só fecha com prova real.

## Fechado na Fase 3 — Capacidade + usuários do FydelisTechOS

- [x] Capacidade por tabela muito maior: padrão 1.000.000 de registros,
      teto de desenho 100.000.000, arquivo nasce com 128 bytes e cresce
      só com o uso. Carga provada: 100.002 registros, 6,55 MB, 0,75 s.
- [x] Registro variável até 1 MiB; registro pequeno não desperdiça
      512 bytes; anexo blob separado até 32 MiB com CRC.
- [x] Índice hash por id e por campo buscado, sem varredura completa;
      reconstruível se corromper, sem perder dados.
- [x] Journal por operação em vez de copiar o arquivo inteiro; queda no
      meio da escrita recupera sem corromper; backup/restauração de
      tabela com manifesto e CRC verificados; compactação.
- [x] Migração automática e segura dos arquivos Fase 2, com backup,
      contagem/checksum e volta atrás se falhar.
- [x] Usuários/login do FydelisTechOS: senha só como hash PBKDF2 com
      salt, verificação, troca, bloqueio por tentativas, papéis ligados
      ao uid/fydperm, primeiro admin livre, recuperação local sem apagar
      banco, auditoria sem senha nem hash.
- [x] Workbench 3.0 mostra capacidade usada/livre, tamanho do arquivo,
      aviso antes de encher, tamanho de tabela em linguagem simples e
      aba de usuários sem mostrar hash.

## Próximas fases, em ordem

1. **Transporte seguro:** TLS ou túnel autenticado e permissão por
   banco/tabela antes de sair do localhost. Hoje o login protege o
   sistema local, não a rede.
2. **Transações multi-operação** entre tabelas e trava por tabela/
   registro, com contexto por banco sem buffers globais no núcleo.
3. **SQL mais completo:** parser, JOIN, agregação e plano de consulta
   sobre o índice que já existe.
4. **Criptografia em repouso** usando a flag/IV do formato, rotação de
   chave e auditoria assinada.
5. **Instaladores provados:** `.deb` e `.exe`, serviço systemd/Windows e
   atualização assinada; binário Windows testado no PC do Adiel.
6. **Integração:** FYDB como banco do Guard, do FydelisTechOS (login já
   é este), do RealsoftOS e da Neuralese, com migração e teste de carga
   em cada um.

Ordem recomendada: segurança de transporte primeiro, depois transações
e concorrência, SQL e criptografia, instalador e integração por último.
