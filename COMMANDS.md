# Commands do FydelisTechOS

Autor e criador: **Adiel Santos Fontes** (`fyd_`). Nada foi publicado.

No terminal, comece por `ajuda`. Depois use `ajuda <categoria>` ou `ajuda <comando>`. Tab completa o nome e erro de digitação recebe sugestão. Aliases antigos continuam funcionando.

## Como conferir em 1 minuto

```text
ajuda
ajuda rede
ajuda internet
ajuda arquivos
ajuda listar
internet
listar /fyd
```

Comando errado de propósito, para ver a sugestão: `ajudaa`.

## Sistema

| Comando | Uso | Exemplo | O que faz | Nota/alias |
|---|---|---|---|---|
| `versao` | `versao` | `versao` | Mostra a versao do FydelisTechOS. |  |
| `quem_sou` | `quem_sou` | `quem_sou` | Mostra o usuario da sessao atual. |  |
| `login` | `login <usuario> <senha>` | `login adiel <senha>` | Autentica no fydb e abre o desktop. | Nunca compartilhe a senha. |
| `desktop` | `desktop` | `desktop` | Abre a area de trabalho grafica. |  |
| `sair` | `sair` | `sair` | Encerra a sessao e deixa o sistema em espera. |  |
| `reiniciar` | `reiniciar confirmar` | `reiniciar confirmar` | Reinicia o computador. | Admin + confirmar. |
| `desligar` | `desligar confirmar` | `desligar confirmar` | Desliga o computador. | Admin + confirmar. |
| `instalar` | `instalar [APAGAR]` | `instalar` | Detecta discos; APAGAR instala no alvo com backup. | Nunca no disco de boot. |
| `executar` | `executar [arquivo.elf]` | `executar` | Roda ELF em ring 3; sem arquivo roda hello.elf. |  |
| `usb` | `usb` | `usb` | Mostra controladores USB e portas. | Somente leitura. |

## Arquivos

| Comando | Uso | Exemplo | O que faz | Nota/alias |
|---|---|---|---|---|
| `listar` | `listar [caminho]` | `listar /fyd/usuario` | Lista arquivos e pastas do FAT32. | dir |
| `dir` | `dir [caminho]` | `dir /fyd` | Alias antigo de listar. | listar |
| `estrutura` | `estrutura` | `estrutura` | Confere a arvore de pastas /fyd criada no boot. |  |
| `criar_pasta` | `criar_pasta <caminho>` | `criar_pasta /fyd/usuario/projetos/teste` | Cria uma pasta no FAT32. |  |
| `remover` | `remover <alvo> confirmar` | `remover /fyd/tmp/teste.txt confirmar` | Remove arquivo ou pasta. | Admin + confirmar. |
| `copiar` | `copiar <origem> <destino>` | `copiar /fyd/usuario/documentos/a.txt /fyd/tmp/a.txt` | Copia um arquivo no FAT32. |  |
| `lixeira` | `lixeira` | `lixeira` | Lista os itens guardados na lixeira. |  |
| `mkpart` | `mkpart <letra:> <tamanho> confirmar` | `mkpart D: 50M confirmar` | Cria uma particao/unidade. | Admin + confirmar. |
| `rmpart` | `rmpart <letra:> confirmar` | `rmpart D: confirmar` | Remove uma particao/unidade. | Admin + confirmar. |
| `format` | `format <letra:> <sistema> confirmar` | `format D: FAT32 confirmar` | Formata uma unidade. | Admin + confirmar; apaga dados. |
| `fstype` | `fstype <letra:>` | `fstype C:` | Mostra o sistema de arquivos da unidade. |  |
| `bootmode` | `bootmode` | `bootmode` | Mostra se o boot e MBR ou GPT. |  |
| `blkid` | `blkid` | `blkid` | Lista unidades e particoes detectadas. |  |
| `df` | `df` | `df` | Mostra espaco total e livre das unidades. |  |
| `fsinfo` | `fsinfo` | `fsinfo` | Mostra informacoes detalhadas do disco. |  |

## Rede e internet

| Comando | Uso | Exemplo | O que faz | Nota/alias |
|---|---|---|---|---|
| `internet` | `internet` | `internet` | Testa link, DHCP, gateway, DNS e HTTP por etapa. |  |
| `ipconfig` | `ipconfig [/renew]` | `ipconfig` | Mostra IP, MAC e placa; /renew pede IP novo. |  |
| `ping` | `ping <ip>` | `ping 10.0.2.2` | Testa resposta ICMP de um endereco IPv4. |  |
| `traceroute` | `traceroute <ip>` | `traceroute 10.0.2.2` | Rastreia a rota ate um endereco IPv4. |  |
| `dhcp` | `dhcp` | `dhcp` | Solicita IP automatico via DHCP. |  |
| `status_rede` | `status_rede` | `status_rede` | Mostra interface, IP, gateway, DNS e trafego. |  |
| `arp` | `arp` | `arp` | Mostra a tabela ARP conhecida. |  |
| `netstat` | `netstat` | `netstat` | Mostra sockets e portas conhecidos. |  |
| `wifi` | `wifi` | `wifi` | Mostra o estado da interface sem fio/Ethernet. |  |
| `limpar_rede` | `limpar_rede` | `limpar_rede` | Zera os contadores de rede RX/TX. |  |
| `dhcp_servidor` | `dhcp_servidor <iniciar\|parar\|status>` | `dhcp_servidor status` | Controla o servidor DHCP do sistema. |  |
| `bt` | `bt <scan\|conectar\|desconectar>` | `bt scan` | Informa o estado do Bluetooth. | Sem adaptador, avisa sem fingir. |

## Seguranca

| Comando | Uso | Exemplo | O que faz | Nota/alias |
|---|---|---|---|---|
| `fydb` | `fydb` | `fydb` | Mostra o estado do banco do sistema. |  |
| `auditoria` | `auditoria` | `auditoria` | Mostra quantos eventos de auditoria existem. | Somente admin. |
| `cve` | `cve <status\|zerar>` | `cve status` | Mostra ou zera alertas do CVE Guard. |  |
| `fydlog` | `fydlog` | `fydlog` | Mostra os logs internos do sistema. |  |
| `pentest` | `pentest` | `pentest` | Abre a suite de seguranca autorizada. | Uso somente com consentimento. |

## Aplicativos

| Comando | Uso | Exemplo | O que faz | Nota/alias |
|---|---|---|---|---|
| `neuralese` | `neuralese <arquivo.nrl>` | `neuralese /fyd/usuario/projetos/hello.nrl` | Executa um arquivo Neuralese nativo. |  |
| `fydai` | `fydai` | `fydai` | Mostra o estado do fydelisbot e do monitor. |  |
| `json` | `json <texto>` | `json {"fundo":"/fyd/fundo.png"}` | Valida JSON, padrao de leitura do sistema. | Erro mostra linha e coluna. |
| `camera` | `camera` | `camera` | Detecta webcam USB/UVC sem ligar a camera. |  |
| `fydel` | `fydel [arquivo]` | `fydel /fyd/usuario/documentos/nota.txt` | Abre o editor de texto. |  |

## Ajuda

| Comando | Uso | Exemplo | O que faz | Nota/alias |
|---|---|---|---|---|
| `ajuda` | `ajuda [categoria\|comando]` | `ajuda rede` | Mostra categorias ou explica um comando. | help |
| `help` | `help [categoria\|comando]` | `help internet` | Alias antigo de ajuda. | ajuda |
| `historico` | `historico` | `historico` | Lista os ultimos comandos digitados. |  |
| `dizer` | `dizer <texto>` | `dizer Ola, Adiel` | Mostra um texto na tela. |  |
| `limpar` | `limpar` | `limpar` | Limpa a tela do terminal. | cls |
| `cls` | `cls` | `cls` | Alias antigo de limpar. | limpar |

## Segurança

- `remover`, `mkpart`, `rmpart`, `format`, `reiniciar` e `desligar` pedem admin e a palavra `confirmar` no fim.
- `instalar` só detecta; `instalar APAGAR` é a confirmação destrutiva do instalador, com backup antes e nunca no disco de boot.
- `pentest` é para estudo e teste autorizado, com consentimento.
- Senha nunca vai para log, auditoria ou documentação.
