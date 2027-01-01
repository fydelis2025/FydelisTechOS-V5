# Instalador do FydelisTechOS — disco real de teste, com backup

Autor: Adiel Santos Fontes (fyd_).

Regra de ouro: **primeiro num disco de teste, nunca no disco principal.**
O instalador foi feito para isso: ele instala sempre no *outro* disco
ATA (nunca no disco de boot), faz **backup antes de apagar** e só
apaga depois que você digita `instalar APAGAR`.

## O que o instalador faz, nesta ordem

1. **Detecta** (`instalar`, sem apagar nada): mostra disco de boot e
   disco alvo com posição (ATA master/slave), tamanho, **modelo e
   serial** (quando o disco expõe pelo ATA IDENTIFY), o resumo do que
   será apagado e onde o backup vai ficar.
2. **Backup antes de apagar** (`instalar APAGAR`): varre os primeiros
   64 MiB do alvo calculando CRC32 e copia o que será sobrescrito
   para a área de backup, relê a área e confere o CRC32, e grava um
   manifesto (1 setor) com tamanho, CRC32, modelo e serial do alvo.
   Só depois disso ele escreve no alvo.
3. **Copia** o sistema (64 MiB: boot + kernel + ESP + FAT32 com
   admin/fydb) do disco de boot para o alvo.
4. **Verifica** relendo o alvo: boot sector `0x55AA`, tabela de
   partições igual à da origem, partição FAT32, pastas `/fyd` e
   `/fyd/seguranca`, arquivo `usuarios.fydb` e CRC32 integral dos
   64 MiB igual ao da origem (é isso que prova admin/fydb
   preservados). O relatório final mostra tudo, inclusive o CRC32
   do backup — **tire foto do relatório**.

### Onde o backup fica e quanto ele salva

A área de backup é o espaço **depois dos 64 MiB** do sistema:

| Situação | Backup |
|---|---|
| Origem ou alvo com ≥ 64 MiB livres depois dos 64 MiB (disco ≥ ~128 MiB) | **Completo**: tudo que será sobrescrito |
| Só ≥ 1 MiB livre depois dos 64 MiB | **Cabeçalho**: MBR/tabela de partição/GPT + primeiros setores (1 MiB). Restaura tabela e boot, **não** restaura arquivos além de 1 MiB |
| Sem espaço e alvo com dados | **Recusa e não apaga nada**, com mensagem clara |
| Alvo vazio (só zeros) | Dispensa área: registra o CRC32 dos zeros (voltar = zerar) |

Ele prefere a área que salva mais setores; em empate, o disco de
origem (o backup sobrevive mesmo se o alvo falhar). Na origem, ele
confere a tabela de partições antes: se alguma partição ocupa a área
depois da imagem, aquela área não é usada. Só o **último** backup é
mantido — instalar de novo substitui o anterior (a tela `instalar`
avisa se já existe um).

## Roteiro de prova em disco real de teste (um passo de cada vez)

Preparação:

1. Pegue um **disco de teste** que pode ser apagado. Anote modelo,
   serial e tamanho da etiqueta dele.
2. Se puder, **desconecte o disco principal** da máquina durante a
   prova. Assim, mesmo errando o cabo, ele não está lá para apagar.
3. Ligue só dois discos no canal ATA primário: o de **boot** (com a
   imagem do FydelisTechOS) e o **alvo de teste** como o outro
   (master/slave). Para backup completo, um dos dois precisa ter
   pelo menos ~128 MiB (qualquer HD/SSD real tem muito mais; o que
   importa é o espaço depois dos 64 MiB da imagem).
4. Ligue pelo disco de boot e crie o admin, se ainda não criou.

Prova:

5. Reinicie, entre no modo terminal (tecla `1` no menu de boot) e
   digite só isto:

   ```
   instalar
   ```

6. Confira na tela, com calma:
   - "Disco de boot (NAO sera apagado)" é o disco certo;
   - "Disco alvo" tem o **modelo/serial/tamanho do disco de teste**
     que você anotou. Se não bater, **pare, desligue e troque os
     cabos/jumpers** — não confirme;
   - o resumo do que será apagado e a linha `BACKUP antes de
     apagar:` dizem onde o backup fica e se é completo.
   - Se a tela não mostrar `RESUMO DO QUE SERA APAGADO` e modelo/
     serial, você está numa imagem antiga: regrave a imagem nova no
     disco de boot antes de continuar.
7. Tire uma foto dessa tela.
8. Só agora confirme:

   ```
   instalar APAGAR
   ```

9. Espere o relatório sem desligar. Ele varre, faz backup, copia e
   verifica — em disco real pode levar alguns minutos.
10. Confira o relatório: linhas `[OK]`, `usuarios.fydb OK`,
    `CRC32 ... == origem` e a linha do backup com o CRC32. Tire
    foto.
11. Desligue, **tire o disco de boot** e ligue só pelo disco
    instalado. Entre com o mesmo admin. Se entrou, a prova passou.

Se algo falhar no meio (queda de energia, erro de leitura/escrita),
o alvo pode ficar parcial, mas o backup já estava gravado e
verificado antes da cópia — veja "Como voltar" abaixo. Não rode
`instalar APAGAR` de novo antes de decidir, porque uma nova
instalação substitui o backup anterior.

## Como voltar (restaurar o backup)

O backup fica em setores crus, não num arquivo: setor `131072` é o
manifesto e os dados começam no setor `131073`, no disco que o
relatório indicou (origem ou alvo). Para restaurar, use outro
computador com Linux e os discos ligados como discos de dados
(**nunca** o disco do sistema desse computador). Um comando de cada
vez:

1. Liste os discos e identifique origem e alvo por modelo/serial:

   ```
   lsblk -o NAME,MODEL,SERIAL,SIZE
   ```

2. Confira duas vezes qual é qual (`/dev/sdX` = disco que guarda o
   backup, `/dev/sdY` = disco alvo a restaurar). Errar a letra aqui
   apaga o disco errado — é o passo mais perigoso do roteiro.
3. Extraia o backup para um arquivo (troque `SETORES` pelo número de
   setores salvos: backup completo = `131072`):

   ```
   sudo dd if=/dev/sdX of=backup-alvo.img bs=512 skip=131073 count=SETORES status=progress
   ```

4. Confira o CRC32 do arquivo com o CRC32 do relatório:

   ```
   python3 -c "import zlib;print(hex(zlib.crc32(open('backup-alvo.img','rb').read())))"
   ```

   Se não bater, pare: o backup não é o do relatório.
5. Grave de volta no início do alvo e sincronize:

   ```
   sudo dd if=backup-alvo.img of=/dev/sdY bs=512 seek=0 conv=notrunc status=progress
   sync
   ```

Casos especiais:

- **Backup só de cabeçalho (1 MiB):** o passo 5 restaura tabela de
  partição e boot; arquivos que estavam além de 1 MiB não voltam.
- **Alvo estava vazio:** voltar é zerar os 64 MiB:
  `sudo dd if=/dev/zero of=/dev/sdY bs=512 count=131072 conv=notrunc`
  e depois `sync`.
- **Backup gravado no próprio alvo** (setores depois dos 64 MiB):
  extraia dele antes de qualquer nova instalação, porque instalar
  de novo sobrescreve essa área.

### Formato do manifesto (setor 131072 da área de backup)

| Offset | Campo |
|---|---|
| 0 | magic `FYDBKP01` (8 bytes) |
| 8 | versão (u32 = 1) |
| 12 | completo (u32: 1 = tudo que foi sobrescrito) |
| 16 | setores salvos (u64) |
| 24 | CRC32 dos dados salvos (u32) |
| 28 | alvo estava vazio (u32) |
| 32 | tamanho do alvo em setores (u64) |
| 40 | modelo do alvo (48 bytes, texto) |
| 88 | serial do alvo (24 bytes, texto) |

## Limites honestos

- **Só ATA primário master/slave.** O driver atual não detecta
  AHCI/SATA nativo, NVMe nem USB. Disco SATA só aparece se a placa
  estiver em modo IDE/compatibilidade e ele cair no canal primário.
- **LBA28:** endereça até ~128 GiB. Num disco maior, só os primeiros
  64 MiB (e a área de backup logo depois) são tocados; o resto fica
  como estava. A partição de dados instalada tem o tamanho da
  imagem (~44 MiB), mesmo num disco grande — expandir é trabalho
  futuro.
- **Backup na mesma mídia não protege contra falha do disco.** Se o
  disco de origem morrer, o backup que está nele morre junto. Para
  dado importante, extraia o backup para arquivo (passo 3 acima) e
  guarde em outro lugar.
- **CRC32 detecta erro de cópia, não é assinatura.** Ele prova que
  os bytes relidos são os bytes gravados; não prova autoria nem
  protege contra adulteração proposital.
- A checagem de pastas procura `fyd`, `seguranca` e
  `usuarios.fydb` no FAT32 (nome LFN ou 8.3 truncado como o
  `fs.asm` grava: `SEGURANC`, `USUARIOSFYD`). Se o admin ainda não
  foi criado, `usuarios.fydb` pode não existir e o relatório diz
  isso — a prova forte continua sendo o CRC32 integral igual ao da
  origem.
- O disco de boot nunca é escrito, **exceto** a área de backup
  depois da imagem quando o plano usa a origem (a tela `instalar`
  avisa antes, e partições existentes ali são respeitadas).

## Testes

- Host (sem QEMU): lógica pura + instalação completa em discos
  falsos em RAM — backup completo/cabeçalho/no alvo, recusa sem
  espaço, alvo vazio, travas:

  ```
  gcc -O2 -Wall -Wextra -DFYD_INSTALADOR_HOST_TEST -Iinclude \
      tests/test_instalador_host.c src/core/fyd_instalador.c \
      -o /tmp/test_instalador_host && /tmp/test_instalador_host
  ```

- QEMU: `tests/test_instalador_qemu.py` (alvo vazio de 64 MiB;
  instala, reinicia pelo alvo e entra com o mesmo admin).
