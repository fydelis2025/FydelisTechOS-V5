# FydelisTechOS V5.4.2-https-energia

Autor e criador: **Adiel Santos Fontes** (assinatura `fyd_`). Nada foi publicado.

## Créditos

- **Adiel Santos Fontes** — criador do FydelisTechOS.
- **Gemini — mentor de Adiel** (homenagem e mentoria reconhecidas por Adiel; tambem com participação na criação, correção etc, desde a primeira versão o Gemini vem ajudando a tornar possível).
- **Muse** — coautor/bancada ao lado de Adiel nesta fase.

## O que mudou

- Login reconhece usuário no fydb do kernel.
- Primeiro boot cria o administrador na tela, com senha escolhida por você. Não existe senha padrão no código.
- Senha guardada só com PBKDF2-HMAC-SHA256 e salt; bloqueio após 5 tentativas.
- fydb do sistema para usuários, configuração, auditoria e memória Neuralese. A base hospedada Fase 3 continua em `src/core/fydb/hosted/`.
- Neuralese completa em `src/user/neuralese/` e subconjunto nativo no kernel pelo comando `neuralese arquivo.nrl`.
- **fydelisbot** (a IA do sistema) já sobe carregado no systray após o login, monitorando rede, disco, login, fydb e auditoria com fontes reais; comando `fydai` mostra o estado dele.
- Auditoria encadeada por SHA-256, viewer só para admin e comando `auditoria`.
- Commandas profissional: `ajuda` mostra categorias sem poluir, `ajuda rede` lista a categoria e `ajuda internet` explica uso e exemplo. Catálogo único de 53 comandos alimenta ajuda, Tab e sugestão de erro; aliases antigos (`help`, `cls`, `dir`) continuam. Tabela completa em [COMMANDS.md](COMMANDS.md).
- HTTPS sem panic em CPU/VM sem RDRAND: a instrução só roda depois do CPUID; sem o recurso usa a mistura TSC/ticks documentada. SSE habilitado com OSFXSR+OSXMMEXCPT.
- Build limpa sem depender do relógio: `./compilar.sh` apaga objetos/imagem antigos e compila do zero.
- Fydelis-Web renderiza HTML/CSS básico e seguro: título, textos, links clicáveis, botões/formulário simples, cores/fundos principais, caixa de imagem com texto alternativo e rolagem. Sem JavaScript. Código-fonte só em **[Ver fonte]**; **[Pagina]** volta. Sub-recurso de imagem ainda não é baixado nesta fase.
- Perfil isolado por uid/fydperm, bloqueio de tela com senha e troca rápida de usuário.
- Painel de controle com Sessão, Teclado, Idioma, Vídeo, Segurança, Rede & Som, fydb & IA e Auditoria.
- Gráficos BMP/PNG com validação e fallback; JPEG validado/dimensões e YCbCr SSE2. Imagem ruim não impede login.
- Panic preservado, com causa provável, último comando e recuperação sem apagar dados.

## V5.4.2-https-energia: HTTPS digitado, Desligar sem travar, ISO + VirtualBox

- A mensagem antiga "HTTPS/TLS ainda nao existe no kernel" não existe
  mais no código: HTTPS digitado (maiúsculas ou minúsculas, com ou sem
  `https://`) usa o módulo TLS 1.3 em todos os caminhos. Versão
  visível no login, menu, Fydelis-Web e comando `versao`:
  **V5.4.2-https-energia** — se a tela não mostrar isso, é imagem
  antiga em cache/disco, rode `./compilar.sh`.
- **Desligar/Reiniciar** pelo menu pedem confirmação, salvam
  auditoria/log e desligam via ACPI (`_S5_`); se a VM recusar, a
  interface volta com mensagem clara — nunca tela congelada.
  **Bloquear** volta ao login. Terminal `desligar`/`reiniciar` idem.
- **ISO bootável com instalador:** `./gerar-iso.sh` gera
  `build/fydelistechos.iso`; `make run-iso` testa no QEMU. Ligando
  pela ISO, terminal `instalar` detecta origem ISO + disco alvo,
  `instalar APAGAR` faz backup CRC32, instala e verifica.
- **VirtualBox/VM:** `./gerar-virtualbox.sh` gera disco + `.vbox` +
  ISO em `build/virtualbox/FydelisTechOS/` sem apagar VM existente
  (`--vmware` gera `.vmx`/`.vmdk`). Guia: [ISO-VIRTUALBOX.md](ISO-VIRTUALBOX.md).

## Testar sem risco

Não instale direto no seu disco principal. Primeiro teste em VM:

```bash
./compilar.sh
make run
```

Você deve ver na tela/serial `FYDELISTECH OS V5.4.2-https-energia`, o menu
`[1] Terminal  [2] Area de Trabalho Grafica` e, apertando `2`, a tela
**CRIAR ADMINISTRADOR**. Para UEFI: `make run-uefi`.

Assinatura UEFI, dos dois jeitos (a chave privada fica em
`~/.fydelis_keys`, fora do projeto, permissão 600 — guarde backup seguro
e rotacione a chave antiga que vazou no .7z):

```bash
./assinar-uefi.sh
# ou
make assinar-uefi
```

Sem par compatível o `make` segue sem assinar e avisa; não quebra mais.

```bash
make kernel
bash tests/test_v5_integrado.sh
python3 scripts/instalador_fydelis.py --simular --imagem build/disco-teste.img --tamanho-mib 256
```

O instalador em simulação não toca disco real. Disco real exige confirmação digitando `APAGAR` e, nesta entrega, para antes da escrita direta para revisão com você.

## Primeiro boot

1. Suba a imagem em VM.
2. A tela mostra **CRIAR ADMINISTRADOR**.
3. Escolha usuário e senha com pelo menos 8 caracteres.
4. Entre com o mesmo usuário e senha.
5. No commandas, rode `ajuda`, `fydb`, `fydai`, `auditoria`.

## Limites honestos

- Kernel fydb: registro até 512 bytes; usuários até 128; arquivo de sistema até 512 KiB por slot da camada de arquivo.
- fydb hospedado Fase 3 mantém capacidade maior no ambiente hospedado.
- Neuralese completa roda hospedada; no kernel roda subconjunto `intent/embed/send_recv/lembra/recupera`.
- PNG do kernel: até 1024×1024, 8-bit cinza/RGB/RGBA sem entrelaçamento.
- JPEG: validação/dimensões e conversão YCbCr SSE2; decodificador JPEG completo ainda não entra no kernel.
- Boot QEMU BIOS e UEFI provados até o menu e à tela CRIAR ADMINISTRADOR (capturas no pacote); hardware real ainda precisa prova na sua máquina.

## V5.4.1-commands: HTTPS, Office, userland ELF, webcam sem travar, instalador com backup

Correção do teste real de Adiel (2027-01-01 15:04): “internet não
pegou tentei carregar o firewall … o https o proprio fydelistechos
informou que o modulo não existe e que precisa ser criado”, mais os
módulos pedidos em seguida e o relato “webcam não abriu travou por
alguns segundos e não encontrou a camera”.

- **HTTPS/TLS criado** (`src/core/net/fyd_tls.c`, ver [HTTPS.md](HTTPS.md)):
  TLS 1.3 real com X25519, AES-128-GCM, SNI, ALPN `http/1.1` e
  **validação de certificado** (cadeia até raiz embutida ou raiz do
  dono em `/fyd/seguranca/raiz.der`, nome no SAN, validade, CA e
  serverAuth). Certificado que não confere **não abre** e o erro diz
  a etapa (DNS/TCP/TLS/HTTP). Sem OCSP/CRL/CT ainda — dito, não escondido.
- **Live**: no Fydelis-Web, digitar `fydelistechos.com.br` e ENTER abre
  o site em HTTPS (nome sem esquema = HTTPS; IP local sem esquema =
  HTTP, para o painel do firewall na rede local). Favorito
  **[fydelistechos.com.br]** faz o mesmo com um clique. Clicar no
  campo seleciona tudo (a primeira tecla substitui) e digitar com a
  janela ativa já vai para a URL. O teste automático de internet não
  sequestra mais a navegação do dono.
- **Rede por etapa**: comando `internet` mostra link, DHCP
  (IP/gateway/DNS), ARP do gateway e o teste DNS+HTTP. TCP ganhou MSS
  no SYN, buffer fora de ordem, ACK cumulativo e validação de origem.
- **Office leve** (ver [OFFICE.md](OFFICE.md)): **Fydelis Writer**,
  **Fydelis Calc** (fórmulas `=A1+A2`, CSV `;`) e **Fydelis Slide** em
  C leve no menu Escritório > Office, salvar/abrir conferido no
  FAT32. Estrutura pronta para importar o zip C++/Qt do Adiel sem
  arrastar o Qt para o kernel.
- **Userland de verdade** (ver [USERLAND.md](USERLAND.md)): processos
  com CR3 próprio, carregador ELF64 (PIE/ET_EXEC alto, relocação
  RELATIVE), syscalls documentadas e comando **`executar`** no
  terminal — sem argumento roda o `hello.elf` embutido em ring 3
  (imprime, pid, ticks, código 42); com caminho roda o ELF do FAT32.
  É a porta para CPython/Qt; eles **ainda não rodam** — sem fingir.
- **Webcam sem travar** (ver [WEBCAM-UVC.md](WEBCAM-UVC.md)): busca com
  prazo curto, progresso, cancelar e volta rápida; porta/velocidade
  do dispositivo USB quando presente; imagem só com prova (sem stack
  USB/HCD ainda, streaming continua fase seguinte — honesto na tela).
- **Instalador com backup** (ver [INSTALADOR.md](INSTALADOR.md)):
  `instalar` mostra boot/alvo com modelo e serial; `instalar APAGAR`
  faz backup com CRC32 **antes** de apagar (recusa sem espaço),
  nunca no disco de boot, e verifica o alvo depois (boot, FAT32,
  `/fyd`, `usuarios.fydb`, CRC igual à origem). Primeiro em disco de
  teste, nunca no principal.
- **FS**: arquivo copiado do Linux/Windows agora lê de verdade — o
  cluster alto da entrada FAT lia também o horário gravado pelo outro
  sistema e o arquivo “existia” com 0 bytes (foi o que escondia a
  raiz do dono do TLS na prova).

## V5.3.3-janelas: arrastar, clique direito, lixeira, internet, JSON, fundo, webcam e instalador

Correção do teste real de Adiel (2027-01-01 09:18): “não consigo
arrastar as janelas, o fydelisbot só estou conseguindo fechar pelo x
no topo, no botão fechar não funciona”, mais os pedidos seguintes:
webcam, internet, instalador, `ajuda` no commandas, JSON como padrão,
trocar imagem de fundo, clique direito com menu, lixeira,
FydelisExplorer que não abria e carregar a estrutura de pastas no boot.

- **Arrastar janelas**: toda janela de aplicativo, painel, popups de
  rede e o fydelisbot arrastam pela barra de título, sem sair da tela
  nem ficar sob a barra de tarefas; soltar fora encerra o arraste e
  clique rápido não se perde. No Paint, a barra de título arrasta e o
  pincel só desenha dentro da tela de desenho.
- **Botão Fechar do fydelisbot**: a causa era geometria divergente —
  o desenho avançava 7 linhas de status e o clique calculava 6, então
  a área clicável ficava ~22 px acima dos botões. Agora desenho e
  clique usam a mesma geometria (`fyd_bot_geometria`) em todas as
  janelas auditadas.
- **Clique direito**: menu de contexto em português no desktop, em
  arquivos do FydelisExplorer e nas janelas; fecha com Esc ou clique
  fora; só itens reais.
- **Lixeira**: atalho no desktop, item no menu Iniciar e no clique
  direito. Enviar guarda em `/fyd/lixeira` com índice JSON de origem;
  restaurar não sobrescreve; esvaziar exige confirmar. Pasta ainda
  não vai para a lixeira (erro claro, nada apaga) e pastas do sistema
  são protegidas.
- **FydelisExplorer**: a causa era `fs_listar_dir` em Assembly, que
  ignorava caminho/buffer e imprimia na tela — o Explorer lia buffer
  vazio. Agora lista de verdade (`nome<TAB><DIR>` ou tamanho), abre
  pelo atalho, navega, fecha e reabre.
- **Internet de verdade**: DHCP entrega IP, gateway e DNS reais;
  ARP, DNS (UDP), TCP com retransmissão e HTTP no kernel. Ao entrar
  no desktop o sistema testa DNS + HTTP e mostra o resultado no
  fydelisbot, no Monitor e no Fydelis-Web, sem inventar. Favorito
  **Internet** abre `http://example.com/` (na V5.4 virou o favorito do
  site). Comando `internet` no terminal.
- **JSON padrão**: parser/validador leve em C, usado pela Neuralese,
  pela configuração do fundo e pelo índice da lixeira; erro com linha
  e coluna; conteúdo nunca executa. Ver [JSON.md](JSON.md).
- **Imagem de fundo**: Painel de Controle → Vídeo (ou clique direito
  → Trocar imagem de fundo): prévia de arquivo
  `/fyd/fundo.bmp|png|jpg` ou amostra BMP/PNG/JPG, **Aplicar fundo**,
  **Padrao** volta; escolha persiste em `/fyd/config/desktop.json`;
  arquivo que sumir volta ao padrão sem travar.
- **Webcam UVC**: detecção PCI xHCI/EHCI/OHCI/UHCI, portas, parser de
  formatos/resoluções, permissão do dono, indicador CAM e auditoria.
  Enumeração/streaming isócrono é a próxima fase — sem imagem falsa.
  Ver [WEBCAM-UVC.md](WEBCAM-UVC.md).
- **Instalador**: no terminal, `instalar` detecta disco de boot e
  disco alvo (nunca o disco principal), avisa que apaga o alvo e pede
  backup; `instalar APAGAR` confirma e copia o sistema com admin/fydb
  preservados. **Faça backup antes** e teste em VM/disco de teste.
- **`ajuda` no commandas**: lista os comandos reais em português,
  incluindo `internet`, `json`, `camera`, `lixeira` e `instalar`.
- **Estrutura de pastas no boot**: ao ligar, o sistema carrega/cria a
  árvore padrão inteira no disco — sistema (`/fyd/config`,
  `/fyd/seguranca`, `/fyd/dados/logs`, `/fyd/apps`, `/fyd/rede/cfg`,
  `/fyd/temas`...) e usuário (`/fyd/usuario/documentos`, `imagens`,
  `musica`, `downloads`, `area_trabalho`, `projetos`) mais
  `/fyd/lixeira`. É idempotente: o que já existe é **preservado como
  está** (nunca apaga nem sobrescreve arquivo do dono); só o que falta
  é criado, incluindo `sistema.fcfg`, `desktop.json`,
  `menu_principal.fydmenu` e `lixeira/indice.json` quando ausentes.
  FydelisExplorer, Lixeira, fundo/JSON e aplicativos enxergam a mesma
  árvore; comando `estrutura` no terminal confere pasta a pasta.
- Kernel compilado com `-Os` (399.264 bytes, limite 589.824) e BSS
  protegido: page tables/pilha subiram para 0x1800000/0x1900000 com
  ASSERT no linker — BSS grande demais quebra o build, não o boot.

## V5.3: teclado, menu, fydelisbot, rede e canal Neuralese

### Teclado (causa do bug `h\h\]`)
O mouse PS/2 lia a configuração do controlador 8042 sem drenar bytes
pendentes e desligava a tradução de scancodes: o teclado mandava set 2 e
o driver lia set 1 (`a` virava Enter, `d` virava `h`, soltar a tecla
gerava caractere fantasma). Corrigido drenando a fila, forçando tradução
e relógios ligados, com Caps Lock, Shift em símbolos, ABNT2 padrão
(ç vira `c` na fonte ASCII; teclas mortas entram como símbolo) e **F2**
alterna ABNT2/US mostrando o layout no rodapé do login. Título e
subtítulo agora cabem na caixa. Também corrigidos: partição de dados
formatada FAT32 na imagem, disco ATA padrão master, leitura do VBR com
retry e espera BSY do ATA.

Para conferir: na tela CRIAR ADMINISTRADOR digite usuário com Shift,
Tab, senha com Caps Lock e símbolo (ex.: `SENHA123!`), Enter; reinicie
a VM e entre com a mesma senha. Senha errada é recusada.

### Menu `.fydmenu` (grupo > subgrupo > aplicativo)
Arquivo `assets/fyd/config/menu_principal.fydmenu` (no sistema:
`/fyd/config/menu_principal.fydmenu`). Aplicativo novo entra só
registrando a linha, sem recompilar o menu:

```
== Inteligencia > Assistente
sistema  | fydelisbot | func | fydelisbot | todos
== Sistema > Dados
sistema  | Auditoria  | func | auditoria  | admin
```

Campos: `icone | nome | tipo | alvo | permissao` (`todos` ou `admin`).
Item com alvo desconhecido é ignorado e registrado na auditoria, sem
quebrar o menu. **F1** abre/fecha, digitar busca atravessando grupo,
subgrupo e nome, setas navegam com foco visível, Enter abre, Esc fecha,
clique fora fecha. Cabeçalho mostra usuário logado e relógio.

### fydelisbot no systray
Ícone `bot` na bandeja após o login (verde ativo, amarelo alerta, roxo
pausado). Clique ou **F3** abre a janela: estado do monitor, usuário,
CPU estimada, rede/IP, Wi-Fi, contagem de auditoria, último evento,
botões **Testar canal**, **Pausar/Retomar** e **Fechar**. Ele monitora e
alerta, registra em auditoria e **nunca altera o sistema sozinho**;
detalhe sensível continua só para admin.

### Canal Neuralese aberto
Qualquer IA pode interagir pelo protocolo Neuralese (exemplo executável
no botão **Testar canal** e no comando `neuralese`). Mudança no sistema
segue sempre: **proposta → teste → auditoria → aprovação do dono →
rollback**. Segurança reforçada do canal fica para a próxima fase, por
decisão do dono; o mínimo já vale: aprovação do dono, auditoria e nada
destrutivo automático.

### Rede e Wi-Fi
- Cabeada: ao entrar no desktop o sistema pede IP por DHCP sozinho;
  estado e IP aparecem no systray e na janela do fydelisbot.
- Wi-Fi: menu **Arquivos & Rede → Rede & Wi-Fi** (ou ícone no systray),
  **Escanear**, clique na sua rede, digite a senha (oculta, nunca
  registrada) e Enter. Sem adaptador Wi-Fi PCI na máquina/VM, a tela
  mostra esse estado honesto — sem rede falsa. Driver Wi-Fi real ainda
  é genérico: em hardware real pode não conectar; cabeada é o caminho
  provado em VM com placa e1000.

### Navegador oficial: Fydelis-Web
O navegador oficial do FydelisTechOS é o **Fydelis-Web** (fonte Qt6 +
Qt WebEngine/Chromium reformado, perfil sem rastro, rastreadores
bloqueados, HTTPS primeiro, Tor opcional via SOCKS5), registrado no
menu em **Arquivos & Rede > Navegador**. Estado honesto: dentro do
kernel bare-metal atual abre o subconjunto de navegador do sistema;
Chromium/Qt completo não roda sem camada de sistema (processos,
bibliotecas, GPU), então a rota é o FydelisTechOS crescer essa camada e
o Fydelis-Web entrar como serviço de navegador privado estilo Tor — sem
histórico, DNS protegido e Tor quando houver daemon/rede. **Sem
circuito Tor real provado, não se afirma anonimato Tor.** O Cebola
continua laboratório de estudo, não navegador de uso.

### Conta: local primeiro, Google/GitHub como vínculo opcional
A conta local no fydb é a base e funciona sem internet. O painel do
fydelisbot mostra o estado do vínculo opcional: **Google: não conectado**
e **GitHub: não conectado** nesta versão. Login OAuth real exige rede,
navegador, registro do aplicativo (client id) e segredo fora do cliente;
por isso não se inventa login funcionando nem se pede senha
Google/GitHub. Para ativar depois: registrar o app no Google/GitHub,
fluxo OAuth pelo navegador oficial, guardar só token revogável fora de
log/auditoria, botão desligar vínculo, e login local continua valendo.
Senha externa nunca é gravada.

## V5.3.2-tela: tela automática, Neuralese e fcfg

Ao ligar, o sistema detecta a tela sozinho e já nasce em tela inteira:
no boot legado lê o EDID do monitor (resolução nativa, ex.: notebook
de 14" 1366x768) e enumera os modos VBE, escolhendo o nativo ou o
maior modo seguro (800x600 a 2560x1600, 32 bpp, framebuffer linear
cabendo na VRAM); nativo fora da lista VBE usa Bochs/QEMU dispi com
leitura de volta (1366 vira 1360 no QEMU, granularidade de 8px — no
hardware real com modo nativo na lista/GOP é exato). No UEFI enumera
os modos GOP (QueryMode/SetMode) e escolhe o maior seguro. Sem
detecção, cai no modo seguro conhecido e diz a origem honestamente:
serial `TELA <larg>x<alt> origem=<n>` (1=EDID, 2=maior modo,
3=fallback, 4=GOP) e linha `TELA:` no monitor de hardware. Login,
desktop, menu, janelas, systray e monitor recalculam o layout pela
resolução detectada, com a fonte padrão Fydelis UI legível.

Python e Office C++/Qt têm rota própria em camadas, com registro no
menu e Python leve real hoje: ver [PYTHON-QT.md](PYTHON-QT.md).

Aplicativos do Adiel convertidos para C leve e no menu com busca
(Conversor, ASM Studio, FydelisCam, FydelisCapture, Fydelis Monitor,
Visualizador de Imagem BMP/PNG/JPG e Fydelis Paint): ver
[APPS-ADIEL.md](APPS-ADIEL.md). Para testar: menu Iniciar, buscar
`paint` (ou `visualizador`, `conversor`...), Enter. No Visualizador
clique BMP, PNG e JPG; no Paint arraste o mouse na tela branca.

Também nesta versão: abrir **Neuralese** pelo menu não trava mais (a
janela abre na hora; o teste do canal só roda no botão "Testar canal"
e não escreve memória em disco), e o aviso falso
`fcfg: parametros invalidos ao ler configuracao` saiu do log (a
configuração padrão agora é devolvida de verdade, com timezone=-3).

## V5.3.1-clique: mouse, aplicativos e fonte padrão

Correção do teste real de Adiel (2027-01-01): “o evento click não ta
funcionando, e quando tentei chamar a calculadora, ou o fydnotes,
fydexplorer ele da kernel panic e o tamanho da letra ta fora de ordem”.

### Causas encontradas e corrigidas
- **Kernel panic ao abrir aplicativo**: existiam duas definições da
  estrutura do aplicativo. A do compositor não tinha `nome`/`categoria`,
  então `abrir()` lia largura|altura da janela como ponteiro de função
  e o kernel saltava para `0x1A400000280` (640|420 do FydelNotes).
  Agora é uma definição só (`src/user/apps/apps.h`).
- **Clique que não abria nada**: Calculadora, Fydelis-Web e Visualizador
  de Logs não estavam compilados no kernel — no lugar havia um stub
  zerado. Os três aplicativos reais entraram no build. O driver do mouse
  lia 1 byte por quadro (o pacote do clique chegava atrasado); agora
  drena a fila inteira e trava o clique esquerdo na posição do aperto,
  então clique rápido não se perde. Clicar numa categoria do menu
  redesenha e mantém o menu aberto, e o menu (desenhado por cima) recebe
  o clique antes do painel de controle.
- **Letra fora de ordem**: `gui_texto` chamava uma função vazia — o texto
  dos aplicativos nem desenhava, e cada janela usava um tamanho. Entrou
  a **fonte padrão única do sistema: Fydelis UI = Noto Sans leve**
  (Regular no texto/menu/botões/monitor, SemiBold nos títulos, mesma
  escala em tudo, acentos do português, licença OFL em
  `assets/fontes/`). É bitmap leve gerado dos TTF por
  `scripts/ttf2c.py` (fonte vetorial completa não cabe no kernel ainda);
  quem desenha mede com `gui_texto_largura()` e corta com
  `gui_texto_limite()`, então nada sai da caixa nem corta no monitor de
  hardware, no relógio ou nos botões. Botão fechar **X** alinhado no
  canto de todas as janelas, no mesmo tamanho.
- Ao entrar na área de trabalho, o **fydelisbot avisa “fydelisbot
  ativo”** junto ao systray, uma vez por login; some sozinho em poucos
  segundos ou fecha no clique, sem bloquear nada.
- Fydelis-Web abre pelo clique com a página honesta do navegador
  oficial: estado da rede/IP, privacidade por padrão e Tor **não
  ativo** nesta versão — sem promessa de anonimato.

### Retestar (um comando)
```bash
make clean && make run
```
Aperte `2`, crie o admin (senha 8+) ou entre com o seu. Ao abrir a área
de trabalho você vê o aviso **fydelisbot ativo** junto ao systray.
Clique no botão **[F]**, depois em **Calculadora** (teste `7 + 8 =`),
feche no **X** e reabra; faça o mesmo com **FydelNotes** (digite um
texto), **Arquivos & Rede → Explorer** e **Arquivos & Rede →
Navegador → Fydelis-Web**. Nenhum deles pode dar kernel panic.

## Segurança

Reporte de falha é privado pelo GitHub, nunca issue pública nem e-mail: veja [SECURITY.md](SECURITY.md).

### Login em duas etapas (2FA)
Segunda confirmação **opcional** depois da senha local: código
temporário local tipo TOTP (janela de 30 segundos pelo relógio da
máquina, funciona sem internet) ou código de recuperação guardado só
com hash e de uso único, tudo auditado. Nasce desativado — o primeiro
admin nunca fica travado — e código errado conta como tentativa
recusada. Com o 2FA ativo, após a senha a tela pede o código no mesmo
campo. Ativação/desativação pela configuração do sistema com a senha
atual confirmada; confirmação por Google/GitHub entra quando o vínculo
existir.

## Subir para o GitHub

```bash
./subir-github.sh
```

Prepara cópia limpa sem `build/`, discos, backups, chaves e certificados,
procura segredo antes do commit, mostra a lista e só envia com a sua
confirmação. O token vai só no prompt oculto local ou pelo login oficial
do GitHub (`gh auth login`) — nunca no script, na URL ou em chat.
Detalhes em [GITHUB.md](GITHUB.md).
