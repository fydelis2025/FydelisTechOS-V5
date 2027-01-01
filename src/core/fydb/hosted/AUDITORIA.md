# Auditoria do núcleo FYDB v2 (fydb_0_azug.asm, 1.092 linhas)

Autor do núcleo: Adiel Santos Fontes. Auditoria e Fase 1: Muse coautor.
Nada aqui é defeito inventado: cada item cita a função onde foi visto.

## Acertos (o que já estava bem desenhado)

- **Formato simples e auditável**: cabeçalho fixo de 64 bytes + slots contíguos
  de `1 + tam_registro`, byte de estado livre/ocupado. Dá para ler o arquivo
  no olho, do jeito que um banco nativo de SO deve ser.
- **Pré-alocação na criação** (`fydb_init`): grava todos os slots zerados e só
  depois o cabeçalho — arquivo nasce íntegro ou não nasce.
- **Hint `proximo_livre`** com varredura circular (`encontrar_slot_livre`):
  inserir não varre sempre do zero.
- **Permissão checada em toda operação** (`checar_permissao` + FydPerm),
  modo padrão 0600, dono = credencial ativa.
- **Cache de cabeçalho com dono** (`garantir_cabecalho` + `fd_atual`):
  não relê o cabeçalho a cada operação, e recarrega ao trocar de fd —
  é isso que permite alternar banco principal/auditoria/CVE no server.
- **`fsync` nas gravações** (`salvar_cabecalho`, `fydb_escrever`): não finge
  que gravou.
- **Códigos de erro consistentes** (0, -1 IO, -2 não encontrado, -3 cheio,
  -4 parâmetro, -5 permissão) e validação de índice/tamanho na maioria
  das funções. Alinhamento de pilha System V correto nas chamadas.

## Problemas reais encontrados (e o que a Fase 1 fez)

1. **BUG em `fydb_buscar` — leitura curta nunca detectada.** Depois do
   `fs_ler`, o código chamava `tamanho_slot`, que sobrescreve `rax`, e
   comparava `rax` com o tamanho esperado: sempre igual. Arquivo truncado
   passava como busca válida. **Corrigido**: bytes lidos guardados em `r10`
   antes da chamada.
2. **`fydb_init` destruía arquivo existente inválido.** Assinatura errada ou
   leitura falha caíam em `.criar_novo`, sobrescrevendo o que estivesse lá.
   **Corrigido**: só cria se o arquivo estiver vazio (tamanho 0 via
   `SEEK_END`); arquivo estranho/truncado/corrompido retorna erro intacto.
   Coberto por teste.
3. **Sem checksum**: cabeçalho adulterado/corrompido era aceito se assinatura
   e versão batessem; `qtd_atual` podia dessincronizar sem ninguém perceber.
   **Fase 1 (formato v3)**: CRC32 do cabeçalho nos bytes reservados 53..56 +
   contador de geração 57..60. Arquivos v2 são lidos e migrados para v3 na
   primeira gravação. Coberto por teste (adulterar `qtd_atual` → erro).
4. **Sem journal/transação**: queda entre gravar o slot e gravar o cabeçalho
   deixava `qtd_atual`/`proximo_livre` dessincronizados. **Fase 1**: journal
   de arquivo inteiro na camada C (`fyd_journal.c`) — antes de cada mutação
   no server, copia o banco para `<banco>.journal` (tmp + rename + fsync);
   na abertura, journal presente = operação não confirmada desfeita inteira.
   Custo O(tamanho) por escrita; journal por slot é a Fase 2.
5. **Campos do cabeçalho sem validação de faixa** (`garantir_cabecalho`):
   `tam_registro`, `max_registros`, `qtd_atual`, `proximo_livre` absurdos
   eram aceitos. **Corrigido**: faixas validadas a cada recarga
   (tam 1..512, max 1..1.000.000, qtd ≤ max, próximo ≤ max).
6. **Estado de slot desconhecido tratado como ocupado/livre** (`fydb_ler`,
   `fydb_escrever`): byte diferente de 0/1 é corrupção, não registro.
   **Corrigido**: retorna erro de IO.
7. **`fydb_buscar` sem proteção de overflow** em `offset + tam_campo`.
   **Corrigido**: cada parcela validada antes da soma.
8. **`max_registros` sem teto** (`fydb_init`): valor gigante tentava
   pré-alocar arquivo absurdo. **Corrigido**: teto de sanidade 1.000.000.
9. **Buffers globais únicos** (`buf_cabecalho`, `buf_slot`, `fd_atual`,
   credenciais): um banco "ativo" por vez, sem reentrância. Não é bug para
   o FydelisTechOS single-task, mas o server precisa de trava global —
   **feito** (mutex/CRITICAL_SECTION serializa todas as operações).
   Reentrância de verdade (contexto por banco) é Fase 2/3.
10. **Busca linear sem índice** (`fydb_buscar`, `encontrar_slot_livre`):
    O(n) por operação. Correto e simples para a Fase 1; índice hash/B-tree
    é a Fase 2.
11. **Cripto flag/IV e flags reservados sem uso**: campos existem no formato,
    nenhuma função os lê. Mantidos reservados; criptografia em repouso é
    fase futura, com desenho próprio (não ligar flag sem algoritmo).
12. **Leituras/escritas parciais**: o Assembly espera transferência exata;
    `read()`/`write()` do POSIX podem transferir menos. **Resolvido na
    camada `fs_*`** (`fs_posix.c` repete até completar ou dar erro/EOF).
13. **`fydb_sincronizar` sem checar permissão/cabeçalho** e `fs_fechar`
    importado sem uso: inofensivos, registrados para a Fase 2.
14. **Layout do cabeçalho desalinhado** (tam_registro no offset 5,
    permissões no 37): funciona em x86_64, mas exige cuidado se um dia
    portar para ARM (acesso desalinhado pode falhar). Registrado.
15. **Faltava `.note.GNU-stack`**: linker marcava pilha executável.
    **Adicionado** ao final do Assembly.

## O que a Fase 1 NÃO resolve (fases seguintes)

- Índice (hash/B-tree) e busca por campo tipado — Fase 2.
- Journal por slot + transações multi-operação — Fase 2.
- Contexto por banco (vários bancos/threads sem trava global) — Fase 2/3.
- Autenticação no protocolo do server (hoje: só localhost, sem senha) —
  antes de escutar fora de 127.0.0.1.
- Criptografia em repouso usando flag/IV do cabeçalho — fase própria.
- CRC por slot (hoje só cabeçalho + journal) — avaliar na Fase 2, pois
  muda o tamanho do slot.
- Feed automático de CVE (NVD etc.): hoje o controle de CVE é cadastro
  manual/consulta; importar feed é fase seguinte, defensiva.
