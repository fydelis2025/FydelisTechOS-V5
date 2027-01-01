# ==========================================
# FYDELIS TECH OS — FydelTerm Kernel Makefile
# v5.0: Arquitetura Modular + build/ Isolado
# ==========================================

ASM       = nasm
ASFLAGS   = -f elf64 \
            -I include/ \
            -I include/kernel/ \
            -I include/core/ \
            -I include/drivers/ \
            -I include/fs/ \
            -I include/security/ \
            -I include/graphics/ \
            -I include/ui/ \
            -I include/syscalls/ \
            -I include/utils/ \
            -I src/ \
            -I src/kernel/include/ \
            -I src/arch/x86_64/include/ \
            -Wall

LD        ?= $(shell command -v x86_64-elf-ld 2>/dev/null || echo ld)
LDFLAGS   ?= -T src/boot/linker.ld --oformat binary

CC        ?= $(shell command -v x86_64-elf-gcc 2>/dev/null || echo gcc)
CFLAGS    = -Os -fno-strict-aliasing -m64 \
            -ffreestanding \
            -fno-pie \
            -fno-pic \
            -fno-stack-protector \
            -fno-builtin \
            -nostdlib \
            -mcmodel=kernel \
            -mno-red-zone \
            -mno-mmx \
            -mno-sse \
            -mno-sse2 \
            -I include/ \
            -I include/core/ \
            -I include/drivers/ \
            -I include/fs/ \
            -I include/security/ \
            -I include/graphics/ \
            -I src/core/multimidia/include/ \
            -I include/ui/ \
            -I src/ \
            -I src/kernel/include/ \
            -I src/core/include/ \
            -I src/arch/x86_64/include/ \
            -Wall \
            -MMD -MP

PYTHON    = python3
SBSIGN    ?= sbsign
SBVERIFY  ?= sbverify

# ==========================================
# CAMINHOS BASE
# ==========================================
ROOT_DIR    = .
SRC_DIR     = src
BOOT_DIR    = $(SRC_DIR)/boot
KERNEL_DIR  = $(SRC_DIR)/kernel
CORE_DIR    = $(SRC_DIR)/core
DRV_DIR     = $(SRC_DIR)/drivers
GRAF_DIR    = $(SRC_DIR)/graphics
UI_DIR      = $(SRC_DIR)/ui
USER_DIR    = $(SRC_DIR)/user
VIRT_DIR    = $(SRC_DIR)/virtual
SEC_DIR     = $(SRC_DIR)/security
PENTEST_DIR = $(SRC_DIR)/pentest
TOOLS_DIR   = scripts
ASSETS_DIR  = assets
INC_DIR     = include
BUILD_DIR   = build

# Chaves UEFI
KEYS_DIR   ?= $(BOOT_DIR)/keys
UEFI_KEY   ?= $(if $(wildcard $(KEYS_DIR)/fydelis_db.key),$(KEYS_DIR)/fydelis_db.key,$(if $(wildcard $(HOME)/.fydelis_keys/fydelis_db.key),$(HOME)/.fydelis_keys/fydelis_db.key,$(if $(wildcard $(BOOT_DIR)/keys/DB.key),$(BOOT_DIR)/keys/DB.key,)))
UEFI_CRT   ?= $(if $(wildcard $(KEYS_DIR)/fydelis_db.crt),$(KEYS_DIR)/fydelis_db.crt,$(if $(wildcard $(HOME)/.fydelis_keys/fydelis_db.crt),$(HOME)/.fydelis_keys/fydelis_db.crt,$(if $(wildcard $(BOOT_DIR)/keys/DB.crt),$(BOOT_DIR)/keys/DB.crt,)))
UEFI_CER   ?= $(if $(wildcard $(KEYS_DIR)/fydelis_db.cer),$(KEYS_DIR)/fydelis_db.cer,$(if $(wildcard $(HOME)/.fydelis_keys/fydelis_db.cer),$(HOME)/.fydelis_keys/fydelis_db.cer,$(if $(wildcard $(BOOT_DIR)/keys/DB.cer),$(BOOT_DIR)/keys/DB.cer,)))

# OVMF
OVMF_CODE    ?= /usr/share/OVMF/OVMF_CODE_4M.fd
OVMF_VARS    ?= /usr/share/OVMF/OVMF_VARS_4M.fd
OVMF_SB_CODE ?= /usr/share/OVMF/OVMF_CODE_4M.ms.fd
OVMF_SB_VARS ?= /usr/share/OVMF/OVMF_VARS_4M.ms.fd

# ==========================================
# ASSETS GRAFICOS
# ==========================================
HEADERS_ASSETS = \
    $(INC_DIR)/icones.h \
    $(INC_DIR)/fontes_ui.h \
    $(UI_DIR)/desktop/fontes_ui.c \
    $(INC_DIR)/wallpaper.h \
    $(INC_DIR)/menu_principal_data.h

# ==========================================
# ARQUIVOS OBJETO (ESPELHADOS EM build/)
# ==========================================
REL_OBJS = \
    $(KERNEL_DIR)/kernel.o \
    $(CORE_DIR)/exec/exec.o \
    $(UI_DIR)/desktop/fontes_ui.o \
    $(UI_DIR)/desktop/desktop_top_bar.o \
    $(UI_DIR)/desktop/desktop_widgets.o \
    $(UI_DIR)/desktop/taskbar.o \
    $(UI_DIR)/desktop/start_menu.o \
    $(UI_DIR)/desktop/login_screen.o \
    $(UI_DIR)/desktop/control_panel.o \
    $(KERNEL_DIR)/boot_config.o \
    $(SRC_DIR)/arch/x86_64/mem/pmm.o \
    $(SRC_DIR)/arch/x86_64/mem/paging.o \
    $(SRC_DIR)/arch/x86_64/cpu/apic.o \
    $(SRC_DIR)/arch/x86_64/cpu/idt.o \
    $(SRC_DIR)/arch/x86_64/cpu/gdt.o \
    $(CORE_DIR)/heap.o \
    $(KERNEL_DIR)/context.o \
    $(KERNEL_DIR)/scheduler.o \
    $(KERNEL_DIR)/pcb.o \
    $(KERNEL_DIR)/exceptions.o \
    $(SRC_DIR)/fs/fs.o \
    $(SRC_DIR)/fs/buffer.o \
    $(SRC_DIR)/fs/fyd_filetype.o \
    $(KERNEL_DIR)/editor.o \
    $(UI_DIR)/fydelterm/commands.o \
    $(SRC_DIR)/arch/x86_64/mem/memmap.o \
    $(KERNEL_DIR)/syscall_handler.o \
    $(KERNEL_DIR)/stubs_kernel.o \
    $(GRAF_DIR)/fyd_formatos.o \
    $(KERNEL_DIR)/panic.o \
    $(DRV_DIR)/sys/fyd_energia.o \
    $(SEC_DIR)/cve_guard.o \
    $(PENTEST_DIR)/pentest.o \
    $(SRC_DIR)/bus/pci.o \
    $(DRV_DIR)/block/particao.o \
    $(DRV_DIR)/block/disco.o \
    $(DRV_DIR)/sys/timer.o \
    $(DRV_DIR)/block/ata.o \
    $(DRV_DIR)/input/keyboard.o \
    $(DRV_DIR)/sys/audio.o \
    $(DRV_DIR)/video/video.o \
    $(DRV_DIR)/net/rede.o \
    $(DRV_DIR)/net/net_core.o \
    $(DRV_DIR)/net/dhcp_servidor.o \
    $(DRV_DIR)/net/rede_bridge.o \
    $(DRV_DIR)/net/wifi.o \
    $(DRV_DIR)/sys/bluetooth.o \
    $(SRC_DIR)/arch/x86_64/cpu/cpu.o \
    $(DRV_DIR)/char/impressora.o \
    $(DRV_DIR)/char/usb.o \
    $(DRV_DIR)/char/fyd_uvc.o \
    $(DRV_DIR)/input/mouse.o \
    $(DRV_DIR)/char/texto.o \
    $(VIRT_DIR)/cpu/virt_detect.o \
    $(VIRT_DIR)/cpu/plataforma_detect.o \
    $(VIRT_DIR)/vmx/vmx_init.o \
    $(VIRT_DIR)/svm/svm_init.o \
    $(VIRT_DIR)/guest/vm_core.o \
    $(VIRT_DIR)/vmx/vmexit_handler.o \
    $(VIRT_DIR)/svm/svm_exit_handler.o \
    $(VIRT_DIR)/guest/vm_execucao_loop.o \
    $(VIRT_DIR)/mem/ept_npt.o \
    $(VIRT_DIR)/mem/ept_integracao.o \
    $(VIRT_DIR)/guest/vm_integracao.o \
    $(VIRT_DIR)/guest/vm_disco_interface.o \
    $(VIRT_DIR)/guest/convidado_com_disco.o \
    $(VIRT_DIR)/mem/memvirt.o \
    $(USER_DIR)/entry.o \
    $(USER_DIR)/syscall_stub.o \
    $(USER_DIR)/clients/vm_client.o \
    $(USER_DIR)/clients/net_client.o \
    $(USER_DIR)/clients/security_client.o \
    $(USER_DIR)/init.o \
    $(GRAF_DIR)/render/amd_gpu.o \
    $(GRAF_DIR)/render/fb_server.o \
    $(GRAF_DIR)/render/fb_generico.o \
    $(GRAF_DIR)/render/gop.o \
    $(GRAF_DIR)/render/gpu_dispatch.o \
    $(GRAF_DIR)/render/intel_gpu.o \
    $(GRAF_DIR)/render/pci_gpu.o \
    $(GRAF_DIR)/render/vesafb.o \
    $(GRAF_DIR)/render/virtio_gpu.o \
    $(CORE_DIR)/hosts_mgr.o \
    $(CORE_DIR)/compat_stubs.o \
    $(CORE_DIR)/fydlog.o \
    $(SEC_DIR)/fycrypto.o \
    $(SEC_DIR)/fydcipher.o \
    $(SEC_DIR)/fydperm.o \
    $(CORE_DIR)/fydb/fydb.o \
    $(SEC_DIR)/fyfire/fyfire_asm.o \
    $(CORE_DIR)/fydai/fydai.o \
    $(CORE_DIR)/fydai/fydai_math.o \
    $(USER_DIR)/apps/fydnotes/fydnotes.o \
    $(USER_DIR)/apps/fydexplorer/fydexplorer.o \
    $(USER_DIR)/apps/acessorios/calculadora.o \
    $(USER_DIR)/apps/fyd_apps_adiel.o \
    $(SRC_DIR)/core/multimidia/src/fyd_mjpeg.o \
    $(USER_DIR)/apps/web/browser.o \
    $(USER_DIR)/apps/office/fyd_office.o \
    $(CORE_DIR)/userland/fyd_userland.o \
    $(USER_DIR)/apps/sistema/visualizador_logs.o \
    $(USER_DIR)/apps/fydconfig/fydconfig.o \
    $(USER_DIR)/apps/fyfire/fyfire_gui.o \
    $(CORE_DIR)/link_stubs.o \
    $(CORE_DIR)/fyd_kernel_fs.o \
    $(CORE_DIR)/fyd_usuarios.o \
    $(CORE_DIR)/fyd_auth_v5.o \
    $(CORE_DIR)/fyd_servicos_v5.o \
    $(SRC_DIR)/security/fyd_audit.o \
    $(SRC_DIR)/security/fyd_sha256.o \
    $(SRC_DIR)/graphics/fyd_bmp.o \
    $(SRC_DIR)/graphics/mb2_fb.o \
    $(SRC_DIR)/graphics/png_kernel.o \
    $(SRC_DIR)/graphics/fyd_sse2.o \
    $(UI_DIR)/desktop/audit_viewer.o \
    $(USER_DIR)/apps/fydai_monitor/fydai_monitor_gui.o \
    $(CORE_DIR)/net/http.o \
    $(CORE_DIR)/net/tcp.o \
    $(CORE_DIR)/net/fyd_internet.o \
    $(CORE_DIR)/net/fyd_tls.o \
    $(CORE_DIR)/fyd_json.o \
    $(CORE_DIR)/fyd_lixeira.o \
    $(CORE_DIR)/fyd_fundo.o \
    $(CORE_DIR)/fyd_instalador.o \
    $(CORE_DIR)/fyd_iso.o

OBJS = $(addprefix $(BUILD_DIR)/,$(REL_OBJS))

-include $(OBJS:.o=.d)

# ==========================================
# ALVO PRINCIPAL
# ==========================================
all: assets $(BUILD_DIR)/BOOTX64.EFI $(BUILD_DIR)/fydelterm.img iso $(BUILD_DIR)/fyd_boot.cfg
	@echo "Build hibrido v5.0 (Legacy + UEFI + Secure Boot) concluido com sucesso!"

$(BUILD_DIR)/fyd_boot.cfg: $(BOOT_DIR)/fyd_boot.cfg
	@mkdir -p $(BUILD_DIR)
	@if [ -f $< ]; then cp $< $@; fi

# ==========================================
# PIPELINE DE ASSETS
# ==========================================
$(ASSETS_DIR)/icones/ethernet.svg: $(TOOLS_DIR)/gerar_kit_icones.py
	@echo "  PY       Gerando icones SVG"
	$(PYTHON) $(TOOLS_DIR)/gerar_kit_icones.py

$(INC_DIR)/icones.h: $(ASSETS_DIR)/icones/ethernet.svg $(wildcard $(ASSETS_DIR)/icones/*.svg) $(TOOLS_DIR)/svg2c.py
	@echo "  PY       SVG -> icones.h"
	$(PYTHON) $(TOOLS_DIR)/svg2c.py

$(INC_DIR)/fontes_ui.h $(UI_DIR)/desktop/fontes_ui.c: $(wildcard $(ASSETS_DIR)/fontes/*.ttf) $(TOOLS_DIR)/ttf2c.py
	@echo "  PY       Fontes -> fontes_ui.h + $(UI_DIR)/desktop/fontes_ui.c"
	$(PYTHON) $(TOOLS_DIR)/ttf2c.py
	@if [ -f $(UI_DIR)/fontes_ui.c ] && [ ! -f $(UI_DIR)/desktop/fontes_ui.c ]; then \
		mkdir -p $(UI_DIR)/desktop && mv $(UI_DIR)/fontes_ui.c $(UI_DIR)/desktop/fontes_ui.c; \
	fi

$(INC_DIR)/wallpaper.h: $(wildcard $(ASSETS_DIR)/wallpapers/*) $(TOOLS_DIR)/img2fb.py
	@echo "  PY       Wallpaper -> wallpaper.h"
	$(PYTHON) $(TOOLS_DIR)/img2fb.py

assets: $(HEADERS_ASSETS)

# ==========================================
# ASSETS/MENU
# ==========================================
MENU_CFG = $(ASSETS_DIR)/fyd/config/menu_principal.fydmenu

$(INC_DIR)/menu_principal_data.h: $(MENU_CFG) $(TOOLS_DIR)/menu2c.py
	@echo "  PY       Menu -> menu_principal_data.h"
	$(PYTHON) $(TOOLS_DIR)/menu2c.py $< $@

# ==========================================
# REGRAS DE COMPILACAO EM build/
# ==========================================
UI_ASSET_OBJS = \
    $(BUILD_DIR)/$(CORE_DIR)/exec/exec.o \
    $(BUILD_DIR)/$(UI_DIR)/desktop/fontes_ui.o \
    $(BUILD_DIR)/$(UI_DIR)/desktop/desktop_top_bar.o \
    $(BUILD_DIR)/$(UI_DIR)/desktop/desktop_widgets.o \
    $(BUILD_DIR)/$(UI_DIR)/desktop/taskbar.o \
    $(BUILD_DIR)/$(UI_DIR)/desktop/start_menu.o \
    $(BUILD_DIR)/$(UI_DIR)/desktop/control_panel.o \
    $(BUILD_DIR)/$(UI_DIR)/desktop/login_screen.o \
    $(BUILD_DIR)/$(SRC_DIR)/fs/fs.o

$(UI_ASSET_OBJS): $(HEADERS_ASSETS)

$(BUILD_DIR)/%.o: %.asm
	@mkdir -p $(dir $@)
	@echo "  AS       $<"
	$(ASM) $(ASFLAGS) $< -o $@

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo "  CC       $<"
	$(CC) $(CFLAGS) -c $< -o $@

# fydai usa float/SSE; CPU/SSE é habilitado no boot (cpu_ativar_recursos).
$(BUILD_DIR)/src/core/fydai/fydai.o: src/core/fydai/fydai.c
	@mkdir -p $(dir $@)
	$(CC) $(filter-out -mno-sse -mno-sse2,$(CFLAGS)) -msse2 -mfpmath=sse -c $< -o $@
$(BUILD_DIR)/src/core/fyd_servicos_v5.o: src/core/fyd_servicos_v5.c
	@mkdir -p $(dir $@)
	$(CC) $(filter-out -mno-sse -mno-sse2,$(CFLAGS)) -msse2 -mfpmath=sse -c $< -o $@

# ==========================================
# BOOTLOADER LEGACY + UEFI
# ==========================================
$(BUILD_DIR)/boot.bin: $(BOOT_DIR)/boot_legacy.asm
	@mkdir -p $(BUILD_DIR)
	@echo "  AS       Bootloader Legacy (MBR)"
	$(ASM) -f bin -I $(INC_DIR)/ -I $(BOOT_DIR)/ $< -o $@
	@sz=$$(stat -c%s $@); \
	if [ $$sz -ne 512 ]; then \
		echo "ERRO: bootloader deve ter 512 bytes!"; \
		rm -f $@; exit 1; \
	fi

$(BUILD_DIR)/BOOTX64_unsigned.EFI: $(BOOT_DIR)/boot_uefi.asm
	@mkdir -p $(BUILD_DIR)
	@echo "  AS       Loader UEFI"
	$(ASM) -f bin -I $(INC_DIR)/ -I $(BOOT_DIR)/ $< -o $@

$(BUILD_DIR)/BOOTX64.EFI: $(BUILD_DIR)/BOOTX64_unsigned.EFI
	@if [ -n "$(UEFI_KEY)" ] && [ -n "$(UEFI_CRT)" ] && [ -f "$(UEFI_KEY)" ] && [ -f "$(UEFI_CRT)" ] && command -v $(SBSIGN) >/dev/null 2>&1; then \
		echo "  SIGN     Assinando com Secure Boot..."; \
		if $(SBSIGN) --key "$(UEFI_KEY)" --cert "$(UEFI_CRT)" --output $@ $< 2>/dev/null; then \
			echo "  [OK]     BOOTX64.EFI assinado"; \
		else \
			echo "  [!] Chave/certificado nao combinam - seguindo SEM assinar (build nao quebra)."; \
			echo "      Rode ./assinar-uefi.sh para gerar par compativel e assinar."; \
			cp $< $@; \
		fi; \
	else \
		echo "  [!] Sem par de chaves UEFI - copiando sem assinar (build nao quebra)."; \
		echo "      Rode ./assinar-uefi.sh ou make assinar-uefi para assinar."; \
		cp $< $@; \
	fi

# ==========================================
# LINK DO KERNEL
# ==========================================
$(BUILD_DIR)/kernel.bin: $(OBJS)
	@mkdir -p $(BUILD_DIR)
	@echo "  LD       Kernel v5.0 - $(words $(OBJS)) modulos"
	$(LD) $(LDFLAGS) $(OBJS) -o $@

# ==========================================
# IMAGEM DE DISCO HIBRIDA
# ==========================================
WALLPAPERS_PNG = $(ASSETS_DIR)/images/splash.png $(ASSETS_DIR)/images/login.png $(ASSETS_DIR)/images/desktop.png

$(BUILD_DIR)/fydelterm.img: $(BUILD_DIR)/boot.bin $(BUILD_DIR)/BOOTX64.EFI $(BUILD_DIR)/kernel.bin $(TOOLS_DIR)/gravar_wallpapers_disco.py $(WALLPAPERS_PNG)
	@mkdir -p $(BUILD_DIR)
	@echo "  IMG      Criando imagem hibrida em $(BUILD_DIR)/..."
	dd if=/dev/zero of=$@ bs=1M count=64 status=none
	@$(PYTHON) -c "import struct; f=open('$@','r+b'); e=lambda t,a,n: bytes([0,0,2,0,t,0xFF,0xFF,0xFF])+struct.pack('<II',a,n); f.seek(446); f.write(e(0xEF,32768,8192)+e(0x0C,40960,90112)+bytes(32)); f.close()"
	dd if=$(BUILD_DIR)/boot.bin of=$@ bs=1 count=446 conv=notrunc status=none
	printf '\125\252' | dd of=$@ bs=1 seek=510 count=2 conv=notrunc status=none
	@if command -v mformat >/dev/null 2>&1 && command -v mcopy >/dev/null 2>&1; then \
		dd if=/dev/zero of=$(BUILD_DIR)/esp.img bs=512 count=8192 status=none; \
		mformat -i $(BUILD_DIR)/esp.img -v "FYDEL_EFI" ::; \
		mmd -i $(BUILD_DIR)/esp.img ::/EFI ::/EFI/BOOT; \
		mcopy -i $(BUILD_DIR)/esp.img $(BUILD_DIR)/BOOTX64.EFI ::/EFI/BOOT/BOOTX64.EFI; \
		if [ -n "$(UEFI_CER)" ] && [ -f "$(UEFI_CER)" ]; then \
			mcopy -i $(BUILD_DIR)/esp.img "$(UEFI_CER)" ::/EFI/BOOT/fydelis_db.cer; \
		fi; \
		dd if=$(BUILD_DIR)/esp.img of=$@ bs=512 seek=32768 conv=notrunc status=none; \
		rm -f $(BUILD_DIR)/esp.img; \
	fi
	@ksz=$$(stat -c%s $(BUILD_DIR)/kernel.bin); \
	if [ $$ksz -gt 589824 ]; then \
		echo "ERRO: kernel.bin tem $$ksz bytes, acima do limite de carga 576 KB (589824)."; \
		echo "Reduza o kernel ou aumente a carga nos bootloaders antes de gerar a imagem."; \
		exit 1; \
	fi
	@echo "  FAT32    Formatando particao de dados (fydb/usuarios)"
	$(PYTHON) $(TOOLS_DIR)/formatar_fat32.py $(BUILD_DIR)/dados.img 90112 FYDEL_DADOS
	dd if=$(BUILD_DIR)/dados.img of=$@ bs=512 seek=40960 conv=notrunc status=none
	rm -f $(BUILD_DIR)/dados.img
	dd if=$(BUILD_DIR)/kernel.bin of=$@ conv=notrunc bs=512 seek=4096 status=none
	@echo "  PY       Gravando wallpapers no disco"
	$(PYTHON) $(TOOLS_DIR)/gravar_wallpapers_disco.py $@ $(ASSETS_DIR)/images

# ==========================================
# ISO HIBRIDA
# ==========================================
# ISO bootavel El Torito (emulacao de disco rigido) com instalador:
# gerador proprio em Python, sem genisoimage/xorriso.
iso: $(BUILD_DIR)/fydelterm.img $(BUILD_DIR)/BOOTX64.EFI
	@echo "  ISO      Criando $(BUILD_DIR)/fydelistechos.iso"
	$(PYTHON) $(TOOLS_DIR)/gerar_iso.py $(BUILD_DIR)/fydelterm.img \
		$(BUILD_DIR)/BOOTX64.EFI $(BUILD_DIR)/fydelistechos.iso
	@echo "ISO pronta: $(BUILD_DIR)/fydelistechos.iso (instalar: terminal > instalar)"

run-iso: iso
	@command -v qemu-system-x86_64 >/dev/null 2>&1 || { echo "[!] Falta QEMU: sudo apt install qemu-system-x86"; exit 1; }
	@echo "Iniciando FydelisTech OS V5.4.2-https-energia pela ISO (CD + disco alvo de teste)..."
	@[ -f $(BUILD_DIR)/alvo-teste.img ] || dd if=/dev/zero of=$(BUILD_DIR)/alvo-teste.img bs=1M count=256 status=none
	qemu-system-x86_64 \
		-drive format=raw,file=$(BUILD_DIR)/alvo-teste.img,if=ide,index=0,media=disk \
		-cdrom $(BUILD_DIR)/fydelistechos.iso \
		-boot d \
		$(QEMU_NET) \
		-m 512M \
		-smp 2 \
		-display gtk -k pt-br \
		-serial stdio

virtualbox:
	./gerar-virtualbox.sh

# ==========================================
# EXECUTAR NO QEMU
# ==========================================
QEMU_NET = -netdev user,id=net0 -device e1000,netdev=net0

run: $(BUILD_DIR)/fydelterm.img
	@command -v qemu-system-x86_64 >/dev/null 2>&1 || { echo "[!] Falta QEMU: sudo apt install qemu-system-x86"; exit 1; }
	@echo "Iniciando FydelisTech OS V5.4.2-https-energia (BIOS Legacy + Rede)..."
	qemu-system-x86_64 \
		-drive format=raw,file=$(BUILD_DIR)/fydelterm.img,if=ide,index=0,media=disk \
		-boot c \
		$(QEMU_NET) \
		-no-reboot \
		-no-shutdown \
		-m 512M \
		-smp 2 \
		-display gtk -k pt-br \
		-serial stdio

run-uefi: $(BUILD_DIR)/fydelterm.img
	@command -v qemu-system-x86_64 >/dev/null 2>&1 || { echo "[!] Falta QEMU: sudo apt install qemu-system-x86 ovmf"; exit 1; }
	@[ -f "$(OVMF_CODE)" ] || { echo "[!] Falta OVMF em $(OVMF_CODE): sudo apt install ovmf"; exit 1; }
	@echo "Iniciando FydelisTech OS V5.4.2-https-energia (UEFI + Rede)..."
	cp -f $(OVMF_VARS) $(BUILD_DIR)/OVMF_VARS_local.fd 2>/dev/null || true
	qemu-system-x86_64 \
		-drive if=pflash,format=raw,readonly=on,file=$(OVMF_CODE) \
		-drive if=pflash,format=raw,file=$(BUILD_DIR)/OVMF_VARS_local.fd \
		-drive format=raw,file=$(BUILD_DIR)/fydelterm.img,if=ide,index=0,media=disk \
		$(QEMU_NET) \
		-m 512M \
		-smp 2 \
		-display gtk -k pt-br \
		-serial stdio

run-secboot: $(BUILD_DIR)/fydelterm.img
	@echo "Iniciando FydelisTech OS v5.0 (UEFI + SECURE BOOT)..."
	cp -f $(OVMF_SB_VARS) $(BUILD_DIR)/OVMF_VARS_sb_local.fd 2>/dev/null || true
	qemu-system-x86_64 \
		-machine q35,smm=on \
		-global driver=cfi.pflash01,property=secure,value=on \
		-drive if=pflash,format=raw,readonly=on,file=$(OVMF_SB_CODE) \
		-drive if=pflash,format=raw,file=$(BUILD_DIR)/OVMF_VARS_sb_local.fd \
		-drive format=raw,file=$(BUILD_DIR)/fydelterm.img,if=ide,index=0,media=disk \
		$(QEMU_NET) \
		-m 512M \
		-smp 2 \
		-display gtk -k pt-br \
		-serial stdio

debug: $(BUILD_DIR)/fydelterm.img
	qemu-system-x86_64 \
		-drive format=raw,file=$(BUILD_DIR)/fydelterm.img \
		$(QEMU_NET) \
		-m 512M -smp 2 -serial stdio \
		-s -S

# ==========================================
# LIMPEZA
# ==========================================
clean:
	@echo "Limpando arquivos de compilacao..."
	rm -rf $(BUILD_DIR)/*
	@echo "Limpo!"

distclean: clean
	rm -f $(HEADERS_ASSETS) $(UI_DIR)/fontes_ui.c

.PHONY: all assets iso run run-iso virtualbox run-uefi run-secboot debug clean distclean


# ===== V5 integrado: testes hospedados e instalador seguro =====
.PHONY: kernel test-v5 instalador-simular neuralese-host fydb-host assinar-uefi
kernel: $(BUILD_DIR)/kernel.bin
	@echo "Kernel V5.4.2-https-energia: $(BUILD_DIR)/kernel.bin"
test-v5:
	bash tests/test_v5_integrado.sh
assinar-uefi:
	bash assinar-uefi.sh
instalador-simular:
	python3 scripts/instalador_fydelis.py --simular --imagem build/disco-teste.img --tamanho-mib 256
neuralese-host:
	$(MAKE) -C src/user/neuralese
fydb-host:
	bash src/core/fydb/hosted/iniciar-fydb.sh --help || true
