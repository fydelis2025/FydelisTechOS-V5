#!/usr/bin/env bash
# Gera a versao VirtualBox/VM do FydelisTechOS (fyd_).
# Autor: Adiel Santos Fontes.
#
# Uso:
#   ./gerar-virtualbox.sh              disco VHD + config .vbox
#   ./gerar-virtualbox.sh --vmware     disco VMDK (VMware)
#   ./gerar-virtualbox.sh "MeuNome"    nome da VM/pasta de saida
#
# Nunca apaga nem sobrescreve VM/disco existente: se ja existir, para
# e avisa. Com VBoxManage instalado, registra a VM pronta (512 MB,
# 2 CPUs, rede NAT placa Intel E1000, disco IDE + ISO no DVD).
set -euo pipefail
cd "$(dirname "$0")"

MODO="virtualbox"
NOME="FydelisTechOS"
for arg in "$@"; do
    case "$arg" in
        --vmware) MODO="vmware" ;;
        --virtualbox) MODO="virtualbox" ;;
        *) NOME="$arg" ;;
    esac
done
SAIDA="build/virtualbox/$NOME"
mkdir -p build/virtualbox

if [ -e "$SAIDA" ]; then
    echo "Ja existe: $SAIDA"
    echo "Nada foi apagado. Renomeie a pasta ou rode com outro nome:"
    echo "  ./gerar-virtualbox.sh \"${NOME}-2\""
    exit 1
fi

if [ ! -f build/fydelterm.img ]; then
    echo "Imagem ainda nao compilada: compilando primeiro..."
    ./compilar.sh
fi
if [ ! -f build/fydelistechos.iso ]; then
    ./gerar-iso.sh >/dev/null
fi
mkdir -p "$SAIDA"
cp build/fydelistechos.iso "$SAIDA/FydelisTechOS.iso"

if [ "$MODO" = "vmware" ]; then
    cp build/fydelterm.img "$SAIDA/$NOME-flat.vmdk"
    SETORES=$(( $(stat -c%s build/fydelterm.img) / 512 ))
    cat > "$SAIDA/$NOME.vmdk" <<EOF
# Disk DescriptorFile
version=1
encoding="UTF-8"
CID=46594445
parentCID=ffffffff
createType="monolithicFlat"

# Extent description
RW $SETORES FLAT "$NOME-flat.vmdk" 0

# The Disk Data Base
#DDB

ddb.virtualHWVersion = "19"
ddb.geometry.cylinders = "130"
ddb.geometry.heads = "16"
ddb.geometry.sectors = "63"
ddb.adapterType = "ide"
ddb.uuid = "$(cat /proc/sys/kernel/random/uuid 2>/dev/null || echo 00000000-0000-0000-0000-000000000000)"
EOF
    cat > "$SAIDA/$NOME.vmx" <<EOF
.encoding = "UTF-8"
config.version = "8"
virtualHW.version = "19"
displayName = "$NOME"
guestOS = "other-64"
memsize = "512"
numvcpus = "2"
ide0:0.present = "TRUE"
ide0:0.fileName = "$NOME.vmdk"
ide1:0.present = "TRUE"
ide1:0.deviceType = "cdrom-image"
ide1:0.fileName = "FydelisTechOS.iso"
ethernet0.present = "TRUE"
ethernet0.connectionType = "nat"
ethernet0.virtualDev = "e1000"
EOF
    echo "VMware pronto: $SAIDA/$NOME.vmx (abra no VMware)"
    exit 0
fi

# VirtualBox: VHD (VBoxManage se houver, senao gerador proprio)
if command -v VBoxManage >/dev/null 2>&1; then
    VBoxManage convertfromraw build/fydelterm.img "$SAIDA/$NOME.vdi" \
        --format VDI >/dev/null
    DISCO="$NOME.vdi"
else
    python3 scripts/gerar_vhd.py build/fydelterm.img "$SAIDA/$NOME.vhd"
    DISCO="$NOME.vhd"
fi

# Configuracao .vbox (importavel mesmo sem registrar)
UUID_VM="$(cat /proc/sys/kernel/random/uuid 2>/dev/null || echo 11111111-2222-3333-4444-555555555555)"
UUID_DVD="$(cat /proc/sys/kernel/random/uuid 2>/dev/null || echo 22222222-3333-4444-5555-666666666666)"
FORMATO="$(echo "${DISCO##*.}" | tr '[:lower:]' '[:upper:]')"
cat > "$SAIDA/$NOME.vbox" <<EOF
<?xml version="1.0"?>
<VirtualBox xmlns="http://www.virtualbox.org/" version="1.19-linux">
  <Machine uuid="{$UUID_VM}" name="$NOME" OSType="Other_64" snapshotFolder="Snapshots">
    <MediaRegistry>
      <HardDisks>
        <HardDisk uuid="{$UUID_VM}" location="$DISCO" format="$FORMATO" type="Normal"/>
      </HardDisks>
      <DVDImages>
        <Image uuid="{$UUID_DVD}" location="FydelisTechOS.iso"/>
      </DVDImages>
    </MediaRegistry>
    <Hardware>
      <CPU count="2"/>
      <Memory RAMSize="512"/>
      <Boot>
        <Order position="1" device="DVD"/>
        <Order position="2" device="HardDisk"/>
      </Boot>
      <Display VRAMSize="64"/>
      <Network>
        <Adapter slot="0" enabled="true" MACAddress="080027465944" type="82540EM">
          <NAT/>
        </Adapter>
      </Network>
      <AudioAdapter enabled="false"/>
    </Hardware>
    <StorageControllers>
      <StorageController name="IDE" type="PIIX4" PortCount="2" useHostIOCache="true" Bootable="true">
        <AttachedDevice type="HardDisk" port="0" device="0">
          <Image uuid="{$UUID_VM}"/>
        </AttachedDevice>
        <AttachedDevice type="DVD" port="1" device="0">
          <Image uuid="{$UUID_DVD}"/>
        </AttachedDevice>
      </StorageController>
    </StorageControllers>
  </Machine>
</VirtualBox>
EOF

if command -v VBoxManage >/dev/null 2>&1; then
    if VBoxManage list vms | grep -q "\"$NOME\""; then
        echo "VM '$NOME' ja registrada no VirtualBox: nao mexi nela."
        echo "Arquivos novos em: $SAIDA"
    else
        VBoxManage createvm --name "$NOME" --ostype Other_64 --register \
            --basefolder "$(pwd)/build/virtualbox" >/dev/null
        VBoxManage modifyvm "$NOME" --memory 512 --cpus 2 \
            --nic1 nat --nictype1 82540EM --boot1 dvd --boot2 disk
        VBoxManage storagectl "$NOME" --name IDE --add ide
        VBoxManage storageattach "$NOME" --storagectl IDE --port 0 \
            --device 0 --type hdd --medium "$(pwd)/$SAIDA/$DISCO"
        VBoxManage storageattach "$NOME" --storagectl IDE --port 1 \
            --device 0 --type dvddrive \
            --medium "$(pwd)/$SAIDA/FydelisTechOS.iso"
        echo "VM registrada no VirtualBox: $NOME"
        echo "Abrir: VBoxManage startvm \"$NOME\""
    fi
else
    echo "VBoxManage nao encontrado: gerei disco + configuracao."
    echo "No VirtualBox: Maquina > Adicionar > $SAIDA/$NOME.vbox"
    echo "ou crie VM 512 MB/2 CPUs, disco IDE $DISCO, DVD FydelisTechOS.iso,"
    echo "rede NAT placa Intel PRO/1000 (E1000)."
fi
echo "Arquivos: $SAIDA/"
