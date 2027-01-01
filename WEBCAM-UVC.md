# Webcam UVC no FydelisTechOS

Driver em `src/drivers/char/fyd_uvc.c`, tela na **FydelisCam**.

## Correção do travamento (teste do Adiel, 2027-01-01)

Relato: "webcam não abriu, travou por alguns segundos e não
encontrou a câmera". Causas encontradas no código antigo:

1. **Espera serial sem limite**: no fim da busca, cada caractere do
   log esperava `while ((inb(0x3FD) & 0x20) == 0) { }` para sempre.
   UART ausente/travada prendia a busca (e a tela) sem volta.
2. **Varredura síncrona e gorda**: a busca rodava inteira dentro do
   clique (e ao abrir pelo menu), sem progresso nem cancelar, e
   sondava as 8 funções PCI de todo dispositivo presente, mesmo
   não-multifunção — até 2048 leituras de configuração com a tela
   congelada.
3. **MMIO sem validação**: lia portas direto do BAR sem conferir
   comando PCI (decodificação de memória), comprimento de
   capacidade nem registrador todo `0xFF`.

Correções: busca como **máquina de estados com prazo curto**
(50 ticks ≈ 0,5 s + teto duro de 6000 leituras PCI), progresso em
`fyd_uvc_msg()`, **cancelar** (`fyd_uvc_cancelar()`, e o botão
Desligar também cancela), só sonda função > 0 em dispositivo
multifunção, serial com espera limitada e BAR/comando/capacidade
validados antes de tocar no controlador. Procurar câmera nunca
trava: no pior caso volta em ~0,5 s com resultado parcial dito na
mensagem.

## O que já é real

- Detecção de controlador USB por PCI: **xHCI, EHCI, OHCI e UHCI**
  (classe 0x0C/0x03), com vendor/product e leitura das portas sem
  resetar o controlador: conectada, habilitada e **velocidade**
  (low/full/high/super-speed conforme o registrador de cada um).
  Se o firmware deixou a decodificação de memória desligada, o
  driver liga só esse bit e confere; controlador ilegível é
  contado (`controladores_ilegiveis`), nunca lido no escuro.
- Parsers de descritores: **dispositivo** (VID/PID/classe),
  **configuração** (interfaces de vídeo classe 0x0E, distinguindo
  VideoControl de VideoStreaming) e **formatos/resoluções** UVC
  (MJPEG, YUY2 e outros GUIDs, FrameBased, H264, VP8, VP9).
- **Permissão do dono antes de ligar**: abrir a FydelisCam não liga
  nada; só o botão **Permitir e iniciar**. Fechar a janela ou clicar
  **Desligar** retira a permissão e cancela a busca.
- Indicador **CAM** na barra de tarefas e na janela, aceso só com
  streaming real.
- Auditoria de busca, cancelamento, permissão, tentativa sem
  permissão e desligar.
- Nada grava sem ação do dono. Sem câmera: mensagem honesta e
  rápida, sem imagem falsa.

## Limite exato (o que ainda falta, dito na tela)

Ainda **não existe stack USB/HCD** neste kernel: sem alocador de
memória DMA, sem transferências de controle no endpoint 0
(GET_DESCRIPTOR/SET_ADDRESS), sem probe/commit UVC e sem streaming
isócrono. Por isso, hoje, mesmo com a câmera plugada, o máximo real
é: "Dispositivo USB na porta N (velocidade); ainda sem enumeração
UVC, sem imagem". Não há como ler os descritores de uma câmera
física nem receber quadro sem o HCD — e o driver não finge que há.

O caminho de integração já está pronto e testado: quando o HCD
existir (UHCI é o menor para começar; xHCI é o mais comum em
notebook atual), ele lê os descritores reais do endpoint 0 e entrega
os bytes em `fyd_uvc_registrar_descritores()`. Só então `camera=1`,
com VID/PID e formatos reais na tela. Streaming continua recusado
(`fyd_uvc_iniciar()` retorna -3) até existir quadro provado;
`streaming`/LED CAM só acendem com imagem de verdade.

## Testes

Teste hospedado (parser + máquina de estados sem travar, com
PCI/MMIO/timer falsos):

```bash
gcc -DFYD_UVC_HOST -Iinclude -Wall -Wextra \
  -o /tmp/test_uvc_host tests/test_uvc_host.c \
  src/drivers/char/fyd_uvc.c && /tmp/test_uvc_host
```

Cobre: sem controlador, xHCI com dispositivo na porta, EHCI vazio,
MMIO ilegível, prazo estourado com PCI lento, progresso/cancelar,
permissão, parsers (inclui descritor cortado e `bLength` zero) e o
registro de descritores do futuro HCD. Não prova câmera física.

QEMU não estava disponível no ambiente de desenvolvimento desta
correção (`qemu-system-x86_64` ausente), então não houve teste com
dispositivo virtual — fica para a rodada de integração.

## Testar no QEMU com webcam USB real (passthrough)

A VM de teste não tem webcam. Num computador com webcam USB, descubra
os IDs no hospedeiro:

```bash
lsusb
```

E passe o dispositivo para o QEMU (troque pelos IDs da sua câmera):

```bash
qemu-system-x86_64 -m 512M -boot c \
  -drive format=raw,file=build/fydelterm.img,if=ide,index=0,media=disk \
  -device qemu-xhci,id=xhci \
  -device usb-host,vendorid=0xXXXX,productid=0xYYYY \
  -netdev user,id=net0 -device e1000,netdev=net0
```

No sistema: abra a **FydelisCam** e clique **Procurar camera** (ou no
terminal: `camera`). O controlador, a porta conectada e a velocidade
aparecem na tela e no serial (`UVC controladores=...`). Sem câmera,
a resposta é imediata — se demorar ou congelar, é regressão: anote a
mensagem da tela e o serial.
