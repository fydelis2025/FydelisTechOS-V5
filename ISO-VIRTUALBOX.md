# ISO bootável, instalador e VirtualBox/VM — FydelisTechOS V5.4.2

Autor e criador: **Adiel Santos Fontes** (assinatura `fyd_`).
Gemini — mentor de Adiel. Muse — coautor/bancada ao lado de Adiel.
Nada foi publicado.

## Gerar a ISO (um comando)

```bash
./gerar-iso.sh
```

Saída: `build/fydelistechos.iso` (ISO9660 + El Torito, emulação de
disco rígido; gerador próprio em `scripts/gerar_iso.py`, sem precisar
de genisoimage/xorriso). Dentro da ISO vão a imagem completa do
sistema (`/BOOT/BOOT.IMG`), o `BOOTX64.EFI` e um `README.TXT`.

Testar a ISO no QEMU (cria um disco alvo de teste de 256 MiB):

```bash
make run-iso
```

## Instalar a partir da ISO

1. Ligue a máquina/VM pela ISO. No menu de boot, tecla `1` = terminal.
2. Digite só isto e aperte ENTER:

   ```
   instalar
   ```

3. Confira na tela: **Origem: ISO de boot** e o **disco alvo** com
   modelo, serial e tamanho. Se não for o disco de teste que você
   separou, **pare** — não confirme.
4. Só então confirme:

   ```
   instalar APAGAR
   ```

O instalador faz **backup antes de apagar** (área depois dos 64 MiB
do alvo, com CRC32 verificado e manifesto), copia o sistema da ISO,
verifica MBR/tabela/FAT32/CRC32 e mostra o relatório — **tire foto**.
Disco que já tem o FydelisTechOS nunca vira alvo da ISO (protege o
principal quando a ISO está anexada na VM).

**Avisos:** faça backup dos seus dados antes; primeiro num **disco de
teste**, nunca direto no disco principal; se puder, desconecte o
disco principal durante a prova. Roteiro completo e como voltar:
[INSTALADOR.md](INSTALADOR.md).

Depois de instalar: desligue, tire a ISO e ligue pelo disco
instalado. No primeiro boot ele pede para criar o administrador.

## Gerar a versão VirtualBox / VM (um comando)

```bash
./gerar-virtualbox.sh
```

Saída em `build/virtualbox/FydelisTechOS/`:

- `FydelisTechOS.vdi` (com VBoxManage) ou `FydelisTechOS.vhd` (sem
  VBoxManage, gerador próprio) — disco IDE com o sistema;
- `FydelisTechOS.iso` — a ISO bootável no DVD;
- `FydelisTechOS.vbox` — configuração da VM (512 MB, 2 CPUs, rede
  NAT com placa Intel PRO/1000 E1000, boot DVD → disco).

Com o VirtualBox instalado, o script já registra a VM pronta:
`VBoxManage startvm "FydelisTechOS"`. Sem VBoxManage, no VirtualBox
use **Máquina > Adicionar** e aponte para o `.vbox`.

**Nunca apaga nem sobrescreve VM existente:** se a pasta/VM já
existir, o script para e avisa. Para outra cópia:
`./gerar-virtualbox.sh "FydelisTechOS-2"`.

VMware:

```bash
./gerar-virtualbox.sh --vmware
```

Gera `FydelisTechOS.vmx` + `FydelisTechOS.vmdk` (flat) na mesma
pasta; abra o `.vmx` no VMware.

## Conferir a versão na tela

Login, menu, Fydelis-Web e comando `versao` mostram
**V5.4.2-https-energia**. Se a tela mostrar outra versão (ou a
mensagem antiga de HTTPS), você está numa imagem antiga em
cache/disco: rode `./compilar.sh` e gere ISO/VM de novo.
