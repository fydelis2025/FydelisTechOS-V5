# Testes V5.4.2-https-energia

- HTTPS/energia QEMU `tests/test_v542_qemu.py` (imagem nova, cliques
  reais, `-cpu qemu64,-rdrand`): login mostra a versão nova no
  serial; desktop sem panic; servidor TLS local confirmou
  `TLSv1.3 TLS_AES_128_GCM_SHA256` e o HTTPS digitado abriu
  (`WEB OK https://10.0.2.2 codigo=200`); `https://www.adielfontes.com.br`
  e `fydelistechos.com.br` deram erro por etapa nesta VM isolada
  (DNS público não responde aqui), sem mensagem antiga e sem panic;
  Reiniciar e Desligar pedem confirmação e Cancelar volta ao
  desktop; Bloquear volta ao login sem travar, login de novo e
  **Desligar agora encerrou o QEMU** (`ENERGIA desligar: ACPI`,
  rc=0) — **RESULTADO v542: 0 FALHA**. Capturas
  `captura-v542-https.png`, `captura-v542-fydelistechos.png`,
  `captura-v542-desligar-confirmar.png`, `captura-v542-bloquear.png`.
  Causa da captura do Adiel: a mensagem antiga não existe mais no
  código — era imagem antiga em cache/disco; agora a versão
  **V5.4.2** aparece no login, menu, Fydelis-Web e `versao`.
  Causa do Desligar travado: portas fixas de VM + `cli/hlt` eterno;
  agora ACPI `_S5_` com confirmação, salvamento de auditoria/log e
  retorno com mensagem clara se a VM recusar.
- ISO QEMU `tests/test_iso_qemu.py`: **0 falha** — ISO boota pelo
  El Torito até a tela de login/criar admin (sessão ISO avisa
  "instale primeiro"); terminal `instalar` detecta origem ISO
  (`ISO origem pronta: /BOOT/BOOT.IMG` via ATAPI), `instalar APAGAR`
  faz backup, copia e verifica (`INSTALADOR OK`); disco instalado
  boota sozinho até o login, cria admin e chega ao desktop.
  Capturas `captura-v542-iso-*.png`. Causas corrigidas: identificador
  El Torito precisa de zeros (SeaBIOS compara os 32 bytes) e o
  bootloader ganhou fallback CHS para a emulação de disco do CD.
- VirtualBox/VM: `./gerar-virtualbox.sh` gerou VHD + `.vbox` válido
  + ISO em `build/virtualbox/FydelisTechOS/`; segunda execução
  recusou sobrescrever; `--vmware` gerou `.vmx`/`.vmdk`. Sem
  VBoxManage nesta VM, registro da VM não foi provado aqui.
- Instalador hospedado: **0 falha** (backup completo/cabeçalho/
  recusa, CRC32, manifesto, relatório). Suíte hospedada completa
  `tests/test_v5_integrado.sh`: **TESTES V5 OK**.
- Catálogo de comandos: **0 falha** (53 comandos).

# Testes V5.4.1-commands

- Catálogo `tests/test_commands_catalogo.py`: **11 OK, 0 falha** —
  53 comandos registrados em `commands.asm` = 53 no catálogo C,
  seis categorias com comandos, `COMMANDS.md` cita todos.
- Terminal QEMU `tests/test_commands_qemu.py`: **13 OK, 0 falha** —
  digitou `ajuda`, `ajuda rede`, `ajuda internet`, `ajudaa`
  (sugestão), `versao` e `listar /fyd`; capturas
  `captura-v541-ajuda*.png`.
- Hospedado: **41 OK, 0 falha** no `test_v5_host` (inclui ajuda por
  categoria/comando, tópico errado com sugestão e Tab pelo catálogo).
- Panic HTTPS corrigido: causa era `rdrand` sem CPUID em
  `fyd_aleatorio` — em CPU/VM sem RDRAND a instrução é #UD. O teste
  HTTPS antigo mascarava com `-cpu qemu64,+rdrand`; agora roda com
  `-rdrand`, digita `https://www.adielfontes.com.br` e
  `fydelistechos.com.br` e exige abrir ou erro por etapa sem panic.
  SSE ganhou OSXMMEXCPT; `./compilar.sh` faz build limpa sem
  depender do relógio. Resultado: **0 falha** — HTTPS local
  TLS 1.3 código 200 sem RDRAND; os dois domínios deram erro DNS
  por etapa nesta VM isolada, sem panic.
- HTML QEMU `tests/test_html_qemu.py`: página tipo Guard servida
  localmente renderiza título/texto/link/imagem-alt/campo, Ver
  fonte mostra o código e Pagina volta; clique no link navega.
  Capturas `captura-v541-guard-*.png`.


Executado nesta VM (QEMU user-net e1000, imagem nova, cliques reais):

- Módulos `tests/test_modulos_qemu.py`: **10 OK, 0 falha** — desktop
  sem panic; **Fydelis Writer** abre pelo menu e digita; **Fydelis
  Calc** e **Fydelis Slide** abrem pelo menu; **FydelisCam** abre e
  procurar câmera volta sem travar; terminal `executar` roda o
  `hello.elf` em **ring 3** (“Ola do userland… pid = 1, ticks”,
  código 42) e volta ao prompt; comando `camera` responde sem travar.
- HTTPS `tests/test_https_qemu.py`: **0 falha** — DHCP
  `10.0.2.15 gw=10.0.2.2 dns=10.0.2.3`; servidor TLS local confirmou
  `TLSv1.3 TLS_AES_128_GCM_SHA256`; serial
  `WEB OK https://10.0.2.2 codigo=200` com raiz do dono lida
  (`TLS raiz do dono bytes=795`); digitar `fydelistechos.com.br`
  nesta VM isolada deu erro por etapa sem travar
  (`WEB ERRO fydelistechos.com.br DNS: DNS nao respondeu`) — a saída
  pública desta VM não responde DNS; na rede cabeada do Adiel o mesmo
  caminho abre o site em HTTPS.
- Hospedados: Office **27/27**, userland **33/33**, UVC **25/25**,
  instalador **29/29** (backup completo/cabeçalho/recusa, CRC32,
  manifesto, relatório), além da suíte V5 anterior.
- Causas corrigidas nesta versão: FAT lia o horário da entrada como
  parte do cluster alto (arquivo copiado do Linux/Windows “existia”
  com 0 bytes); base do usuário em 4 GiB colidia com o identidade do
  kernel que passa de 4 GiB (framebuffer/MMIO) — userland agora em
  512 GiB; busca de câmera com espera serial sem limite e varredura
  síncrona (travava a tela); teste automático de internet podia
  sequestrar a navegação; campo de URL anexava ao texto antigo.
- Kernel 486 KB (limite 576 KB), `-Os`.

Não provado aqui: site público abrindo (DNS público bloqueado nesta
VM — prova é na rede do Adiel, roteiro em HTTPS.md), imagem de webcam
real (sem HCD/streaming ainda), CPython/Qt (userland é a porta, não
o runtime), instalador em disco físico real (provado em imagem/QEMU
e discos falsos; roteiro em INSTALADOR.md).

# Testes V5.3.3-janelas

Executado nesta VM (QEMU, imagem nova, cliques reais por coordenadas):

- Rodada V5.3.3 `tests/test_v533_qemu.py`: **20 OK, 0 falha** —
  desktop sem panic, Explorer abre pelo atalho listando /fyd de
  verdade, arrastar Explorer/Lixeira/FydelisCam/fydelisbot pela barra
  de título, X fecha, clique direito abre menu de contexto, Esc
  fecha, contexto abre Lixeira e Painel na aba Vídeo, fundo trocado
  (prévia BMP + Aplicar + desktop), FydelisCam procura xHCI (8
  portas, 0 conectadas, sem imagem falsa), botão **Fechar** fecha o
  fydelisbot, Fydelis-Web busca página HTTP real no gateway QEMU
  (servidor local recebeu o GET). Serial: DHCP estado=3
  ip=10.0.2.15 gw=10.0.2.2 dns=10.0.2.3; DNS externo falhou nesta VM
  (hospedeiro bloqueia a saída — estado honesto na tela do
  fydelisbot, sem inventar internet); UVC xHCI detectado.
- Instalador/ajuda/JSON `tests/test_instalador_qemu.py`: **5 OK,
  0 falha** — cria admin, desktop, terminal `ajuda` lista comandos,
  `json 123` válido e `json 1,` inválido com linha/coluna,
  `instalar` detecta boot master/alvo slave 64 MiB com aviso,
  `instalar APAGAR` copia (serial INSTALADOR OK), boot só pelo disco
  instalado chega ao login e entra com o mesmo admin (fydb
  preservado). Capturas `captura-v533-ajuda.png`,
  `captura-v533-instalador.png`, `captura-v533-instalado.png`.
- Estrutura no boot `tests/test_estrutura_qemu.py`: **15 OK, 0
  falha** — boot em imagem nova cria as 41 pastas (sistema + usuário
  + lixeira) e os 4 arquivos padrão (`sistema.fcfg`, `desktop.json`,
  `menu_principal.fydmenu`, `lixeira/indice.json`), serial
  `ESTRUTURA pastas=41 criadas=41 falhas=0`; dono cria
  `/fyd/usuario/projetos/meuteste` e copia `meu.json` para
  documentos; reinicia no mesmo disco e nada é recriado nem
  sobrescrito (`criadas=0 preservadas=41 arquivos_preservados=4`),
  conferido também direto no FAT32 (mdir). Capturas
  `captura-v533-estrutura.png` e
  `captura-v533-estrutura-projetos.png`. Causas corrigidas no caminho:
  diretório com mais de 16 entradas perdia o resto (cadeia FAT não
  estendia) e `ler/escrever_diretorio` perdiam o offset entre
  clusters (`mul` destruía `rdx`).
- Hospedado `tests/test_v5_integrado.sh`: **35 OK** + JSON/UVC
  **20 OK** (parser JSON válido/inválido com posição, Neuralese,
  descritores UVC MJPEG/YUY2 com resoluções).
- Kernel 399.264 bytes (limite 589.824), compilado com `-Os`.

Causas corrigidas nesta versão: geometria do botão Fechar divergia
do desenho (~22 px); `fs_listar_dir` ignorava buffer/caminho;
ENTER do terminal nunca entrava no buffer (`ajuda` não reconhecia);
`tx_pacote` trocava tamanho pelo endereço (nenhum quadro saía);
magic cookie DHCP em ordem errada (oferta rejeitada); `ipconfig`
chamava variáveis como função (panic #UD); timer nunca inicializado
(ticks parados, timeouts mortos); BSS invadia page tables/pilha
(boot loop) — PT/pilha subiram com ASSERT no linker.

Regressão completa na imagem final: clique/apps **15 OK**, teclado
ABNT2 **7 OK**, menu/fydelisbot/rede **6 OK**, apps do Adiel
**25 OK**, tela automática 1366×768 + 1920×1080 **15 OK** — tudo
**0 falha**.

Não provado aqui: DNS/HTTP público (hospedeiro desta VM bloqueia a
saída; DHCP/ARP/TCP/HTTP local provados), imagem de webcam real
(sem câmera na VM; detecção xHCI + parser provados, streaming é a
próxima fase), HTTPS/TLS, hardware real. Nada publicado.

---

# Testes V5.3.2-tela

Executado nesta VM (QEMU, imagem nova, cliques reais por coordenadas
via QMP/input-send-event):

- Clique/apps `tests/test_clique_apps_qemu.py`: **15 OK, 0 falha** —
  aviso "fydelisbot ativo" junto ao systray ao entrar no desktop,
  clique no [F] abre o menu, Calculadora abre sem panic e 7+8=15,
  X fecha e reabre, FydelNotes abre, recebe texto, fecha e reabre,
  categoria troca os itens, FydelisExplorer abre/fecha, Fydelis-Web
  abre/fecha, clique no bot da bandeja abre o fydelisbot, clique em
  Configuracoes abre a janela, serial mostra V5.3.2-tela.
- Bateria hospedada `tests/test_v5_integrado.sh`: **32 OK, 0 falha**
  (inclui Python leve print/variavel/soma).
- Tela automatica `tests/test_tela_automatica_qemu.py`: 1366x768 ->
  `TELA 1360x768 origem=1 edid=1366x768` (Bochs/QEMU arredonda a
  largura p/ multiplo de 8), login/desktop tela inteira, Neuralese
  abre/testa/fecha/reabre, Python e Office estado honesto: **15 OK**;
  1920x1080 -> `TELA 1920x1080 origem=1`, login/desktop tela inteira:
  **6 OK**. UEFI/GOP implementado, nao provado em OVMF nesta rodada.
- Apps do Adiel `tests/test_apps_adiel_qemu.py`: **25 OK, 0 falha** -
  Conversor (digita 42), ASM Studio (conferir), FydelisCam (estado
  honesto), FydelisCapture (captura real), Monitor (atualizar),
  Visualizador BMP/PNG/JPG reais (circulo amarelo conferido nos tres;
  IDCT do JPEG corrigido: dividia por 32 em vez de 8), zoom/ajuste,
  Paint desenha com mouse, gera BMP e rele, abre amostra; X fecha
  todos. Capturas `captura-app-*.png`, `captura-login-1366.png`,
  `captura-desktop-1920.png`.
- Teclado `tests/test_teclado_qemu.py`: **7 OK, 0 falha**.
- Menu/bot/rede `tests/test_menu_bot_rede_qemu.py`: **6 OK, 0 falha**.
- Kernel 569 KiB (limite do carregador 576 KiB).
- Capturas: `captura-menu-clique.png`, `captura-calculadora.png`,
  `captura-fydnotes.png`, `captura-fydexplorer.png`,
  `captura-fydelis-web.png`, `captura-fydelisbot-ativo.png`,
  `captura-janela-x-alinhado.png`, `captura-fonte-antes-depois.png`.

Causas corrigidas nesta versão: duas definições diferentes da struct
da janela de aplicativo (o compositor lia `abrir()` no offset de
`w|h<<32` = 0x000001A400000280, o RIP exato do panic do Adiel);
Calculadora, Fydelis-Web e Visualizador de Logs eram stubs zerados,
não compilados no kernel; driver do mouse lia 1 byte PS/2 por frame
e perdia cliques; menu aberto perdia o clique para o painel de
controle; `gui_texto()` era stub vazio e cada módulo desenhava com a
fonte antiga pesada em passo fixo. Agora há uma fonte padrão única,
Fydelis UI (Noto Sans leve Regular/SemiBold, bitmap gerado do TTF —
fonte vetorial completa não cabe no kernel atual), largura medida
antes de desenhar, X alinhado 20x20 no canto das janelas e monitor
de hardware sem corte.

Não provado aqui: hardware real, Wi-Fi real, Tor (não ativo, sem
circuito provado — o Fydelis-Web diz isso na tela), Chromium/Qt
completo no kernel, 1280x720 selecionável (o convidado fixa
1280x1024 nesta VM; as janelas são limitadas pela tela e pela barra
de tarefas no código). Testar primeiro em VM. Nada publicado.

---

# Testes V5.3-teclado

Executado nesta VM (QEMU, imagem nova a cada teste):

- Bateria hospedada `tests/test_v5_integrado.sh`: **31 OK, 0 falha**.
- Teclado `tests/test_teclado_qemu.py`: **7 OK, 0 falha** — símbolos
  ABNT2, usuário "Adiel" com Shift/Backspace, Tab, senha mascarada com
  Caps Lock + símbolo, admin criado e desktop, segundo boot pede
  autenticação, senha errada recusada, login certo no mesmo disco.
- Menu/bot/rede `tests/test_menu_bot_rede_qemu.py`: **6 OK, 0 falha** —
  desktop com systray após login, F1 abre menu grupo/subgrupo, busca
  "fydelisbot" filtra, Enter abre a janela do fydelisbot (monitor ativo,
  IP DHCP 10.0.2.15 na VM, créditos Adiel/Gemini mentor/Muse), busca
  "wifi" filtra, popup Wi-Fi com estado honesto (sem adaptador PCI na VM).
- Capturas: `captura-criar-admin.png`, `captura-desktop-systray.png`,
  `captura-menu-grupo-subgrupo.png`, `captura-fydelisbot.png`.

Causas corrigidas nesta versão: tradução de scancodes desligada pelo
mouse PS/2 (teclado set 2 lido como set 1), subtítulo fora da caixa,
partição de dados sem FAT32, disco ATA padrão, BSS sobre o buraco VGA
0xA0000-0xC0000 (buffers do FAT32 liam 0xFF e o fydb não gravava),
bancos fydb grandes demais para gravar rápido, busca "wifi" sem casar
"Wi-Fi" e alvo wifi caindo na ação de rede.

Não provado aqui: hardware real, Wi-Fi real (driver genérico, sem
adaptador na VM), OAuth Google/GitHub (só estado honesto), instalação
em disco real. Testar primeiro em VM. Nada publicado.
