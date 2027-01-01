# Aplicativos do Adiel no FydelisTechOS

Convertidos para C leve no estilo do sistema, preservando nome,
identidade e assinatura `fyd_`. Código em
`src/user/apps/fyd_apps_adiel.c`, registrados no menu
grupo/subgrupo (`assets/fyd/config/menu_principal.fydmenu`) com busca.
Nenhum segredo/credencial foi encontrado nos pacotes enviados nem
copiado para cá. Nada publicado.

| Aplicativo | Original | Entrou agora | Fase seguinte |
|---|---|---|---|
| Fydelis Conversor | C/GTK, 543 linhas, 64 KiB | Conversão decimal→binário/hexa real (funções `fyd_` do original), digitar e apagar | Calculadora científica completa (seno/log) quando houver float na camada de aplicativos |
| Fydelis ASM Studio | C/GTK4, 1.169 linhas, 180 KiB | Editor leve + conferir mnemônico com erro claro + exemplo | Montar/linkar, executar e depurar (GDB) na fase userland/processos |
| FydelisCam | C++/Qt, ~9.700 linhas, 3,2 MiB | Detecção USB PCI (xHCI/EHCI/OHCI/UHCI), portas, parser UVC, permissão do dono, indicador CAM, auditoria | Enumeração/streaming isócrono UVC (próxima fase); sem imagem falsa |
| FydelisCapture | C++/Qt, ~9.600 linhas, 3,1 MiB | Captura real da tela (framebuffer) com prévia | Salvar BMP em disco quando o fs tiver escrita; câmera idem FydelisCam |
| Fydelis Monitor | C/GTK, 92 KiB | IP real da rede cabeada/DHCP | Conexões por processo quando houver userland/`/proc` |
| Visualizador de Imagem | decodificadores do projeto | Abre **BMP, PNG e JPG** reais (amostras embutidas + `/fyd/imagem.bmp|png|jpg`), zoom/ajuste à janela, erro claro para arquivo inválido | Abrir pelo Explorer com clique no arquivo |
| Fydelis Paint | C++/Qt, 13 MiB (com builds) | Desenhar com mouse (arrastar), paleta, borracha, balde, limpar, gerar BMP e reler, abrir amostra BMP | Gravar BMP em disco (fs escrita), camadas/ferramentas do Qt na camada de sistema |

Office (Writer/Calc/Slide, C++/Qt) ainda será enviado pelo Adiel;
a rota está em [PYTHON-QT.md](PYTHON-QT.md) e o item já está no menu
com estado honesto.

Como testar: menu Iniciar → buscar o nome (ex.: `paint`) → Enter.
No Visualizador, clique BMP/PNG/JPG e veja a mesma imagem abrir nos
três formatos. No Paint, arraste o mouse na tela branca.

| Lixeira | novo no kernel (fyd_) | Enviar/restaurar/esvaziar com confirmação, índice JSON em /fyd/lixeira | Pastas ainda não vão para a lixeira |
