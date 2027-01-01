# Python e C++/Qt no FydelisTechOS — rota em camadas

Autor e criador: **Adiel Santos Fontes** (`fyd_`). Gemini — mentor de
Adiel. Muse — coautor/bancada. Nada publicado.

## A ideia em uma frase

O FydelisTechOS é em **C** no coração. Python e C++/Qt entram como
**aplicativos padrão da camada de sistema**, do mesmo jeito que nos
outros sistemas: o kernel cuida da máquina, e os runtimes rodam por
cima dele. Não se finge que CPython ou Qt completos rodam dentro do
kernel bare-metal atual — eles precisam de processos, memória virtual
por processo e bibliotecas, que são a próxima camada.

## Arquitetura em camadas

```
┌─────────────────────────────────────────────────────────┐
│ Aplicativos do Adiel                                    │
│  Office (C++/Qt) · projetos Python · Fydelis-Web · ...  │
├─────────────────────────────────────────────────────────┤
│ Runtimes da camada de sistema                           │
│  CPython · Qt (Widgets/Gui) · Neuralese · fydb cliente  │
├─────────────────────────────────────────────────────────┤
│ Serviços do sistema                                     │
│  janelas/compositor · arquivos · rede · áudio · fontes  │
│  fydelisbot · auditoria · login/perfis (fydperm)        │
├─────────────────────────────────────────────────────────┤
│ Kernel FydelisTechOS (C + Assembly, assinatura fyd_)    │
│  boot EDID/GOP/VBE · framebuffer · PS/2 · ATA · FAT32   │
│  fydb nativo · rede e1000/DHCP · panic com recuperação  │
└─────────────────────────────────────────────────────────┘
```

Regra da casa: aplicativo nunca fala direto com o hardware. Ele pede
ao serviço (janela, arquivo, rede), o serviço confere permissão
(fydperm) e audita. É isso que deixa Python e Qt entrarem sem quebrar
a segurança do kernel.

## O que já é real hoje (V5.3.2-tela)

- **Menu grupo > subgrupo**: `Escritório > Office > Office (C++/Qt)` e
  `Inteligência > Linguagens > Python` registrados, com busca. Clicar
  abre a janela de estado honesto, sem travar.
- **Python leve no kernel**: subconjunto interpretado de verdade —
  `print("texto")`, `nome = "texto"`, `soma = 20 + 22`, `print(soma)`.
  Sem imports e sem arquivos. Serve para provar o caminho e rodar
  script simples; **não é CPython**.
- **Neuralese** já roda no kernel (subconjunto) e completa hospedada.
- Aplicativos C do sistema (Calculadora, FydelNotes, Explorer,
  Fydelis-Web) já são o padrão de como um app se registra no menu.

## Fases para Python subir de verdade

1. **Userland mínimo** — processos separados com memória própria,
   chamadas de sistema estáveis (arquivo, janela, rede, tempo) e um
   carregador ELF. É a fundação de tudo: sem isso, runtime nenhum
   roda isolado. *Falta: escalonador preemptivo por processo, MMU por
   processo, ELF loader.*
2. **Biblioteca C do sistema (libc própria ou portada)** — o CPython
   e o Qt são escritos em C/C++ e esperam libc, threads e arquivos
   POSIX. *Falta: libc, pthreads, sockets.*
3. **CPython portado** — compilar o CPython para a camada de sistema,
   com módulos do Adiel empacotados (`.fpkg`). Aí os projetos Python
   dele viram aplicativos padrão de verdade, registrados no menu
   `.fydmenu` sem recompilar o kernel.
4. **Qt portado** — QtBase + plugin de plataforma falando com o
   compositor do FydelisTechOS (janela, teclado ABNT2, mouse, fonte
   Fydelis UI). O **Office C++/Qt** entra recompilado para essa
   camada, como aplicativo padrão do grupo Escritório.
5. **Loja/pacotes** — `.fpkg` assinado instala app Python/Qt e
   registra grupo/subgrupo/ícone/permissão automaticamente.

Ordem honesta: cada fase só promete o que a anterior provou. Python
leve de hoje não vira "Python completo" no anúncio; vira completo
quando a fase 3 rodar o script real do Adiel na tela.

## Como um projeto seu entra no menu (hoje e depois)

No formato `.fydmenu` (grupo > subgrupo > aplicativo):

```
== Escritorio
Office | Office (C++/Qt) | arquivo | office_qt | todos
== Inteligencia
Linguagens | Python | terminal | python | todos
```

Item inválido é ignorado e auditado; o menu continua de pé. Quando a
camada de sistema existir, o mesmo registro passa a apontar para o
executável/script do pacote, sem mudar a cara do menu.
