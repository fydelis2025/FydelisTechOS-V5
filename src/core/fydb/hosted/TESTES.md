# Testes — FYDB Fase 3 Capacidade + usuários

Executado em 2026-12-31 na VM Linux de desenvolvimento.

## Comando

```bash
make teste
```

## Resultados reais

- **Núcleo Assembly:** 41 testes, 0 falhas (suíte anterior intacta).
- **Carga em C (`teste_capacidade`):** tudo ok.
  - Tabela de capacidade 1.000.000 nasce com 128 bytes, sem pré-alocar.
  - Registro pequeno ocupa menos de 256 bytes no arquivo; registro de
    texto longo/JSON acima de 512 bytes entra e volta igual.
  - **100.002 registros** inseridos em lote em **0,75 s**, arquivo final
    de **6,55 MB**.
  - Índice por cidade achou 2.000 registros examinando só os 2.000 que
    casam; busca de cliente único já indexada em **0,000001 s** contra
    **0,0877 s** varrendo os 100 mil.
  - Remover sai do índice; blob de 5.000 bytes volta igual com CRC
    conferido; backup restaura e some o registro posterior; índice
    corrompido de propósito não perde dado e reconstrói; cauda
    incompleta de queda simulada é desfeita sem corromper e grava
    depois da recuperação; hash de senha não contém a senha, confere a
    certa e recusa a errada.
- **Integração Workbench anterior:** tudo ok (comandos legados, bancos,
  tabelas, views, consulta, auditoria e catálogo).
- **Integração Fase 3 (`teste_capacidade.py`):** tudo ok.
  - Migração de tabelas Fase 2 reais (`fydelistech.clientes` e tabela
    antiga de usuários com senha em texto puro de teste): dados
    preservados, backup `.fase2.bak` e manifesto `.migracao.txt`
    criados, senha antiga vira hash e não aparece em listagem.
  - Login migrado funciona com a senha antiga, preserva uid e pede
    troca; usuário comum não cria usuário; troca de senha invalida a
    antiga; 5 erros bloqueiam e nem a senha certa entra bloqueado.
  - Registro de 5.000 caracteres entra; capacidade mostra 1.000.000;
    busca por campo indexada; blob volta igual; backup/restauração
    remove o temporário.
  - Auditoria registra bloqueio e **não contém senha nem hash**.
  - `--recuperar-admin` redefine o admin sem apagar o banco; admin
    recuperado entra com uid 0, lista usuários só com `********`, cria
    usuário e desbloqueia.
- **GUI sob Xvfb:** fluxo de conexão tudo ok (servidor antigo explicado,
  Fase 3 entra direto); capturas reais `captura-conexao.png` e
  `captura-workbench.png` mostrando Workbench 3.0, capacidade
  `2 de 1.000.000 registros`, arquivo de 246 B e aba Usuários.
- **`./iniciar-fydb.sh --verificar`** em cópia limpa: compilou, subiu o
  servidor Fase 3, GUI abriu e ficou viva, fechou limpo, código 0.

## Limites honestos

- Windows não compilado/testado nesta VM; prova começa por
  `teste_fydb.exe` e `teste_capacidade.exe` no PC do Adiel.
- Servidor só localhost; login de usuário não é autenticação de rede.
- Carga provada com 100 mil registros; 1 milhão é a capacidade padrão
  do desenho, 100 milhões o teto configurável — disco manda no resto.
