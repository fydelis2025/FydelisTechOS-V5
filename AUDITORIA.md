# Auditoria FydelisTechOS V5.1-integrado

## Causa do login não reconhecer usuário

Não era uma causa só:

1. `fyd_usuarios.o` não estava no Makefile; módulo de usuários não linkava.
2. Tela de login redefinia `FydSessaoAtiva` e quebrava build limpo.
3. Login, auth antigo e fydb hospedado usavam bancos/formatos diferentes.
4. Faltava camada real de arquivo por fd entre fydb Assembly e FAT32.
5. Capacidade de usuários divergia entre abertura e criação.
6. `fydb_buscar` perdia tamanho do slot em registrador volátil e retornava erro de IO em banco válido.
7. Cache de cabeçalho do fydb confundia bancos diferentes reutilizando o mesmo fd.
8. SHA/HMAC Assembly corrompia contexto: buflen sobre o buffer e área W além do contexto declarado; PBKDF2 podia cair. Substituído por C freestanding conferido contra vetores.
9. Havia senha padrão e registro de senha na serial no caminho antigo. Removidos; busca no pacote não encontra as senhas antigas.
10. Chave privada UEFI estava dentro do .7z enviado. Ela foi excluída do pacote; troque/rotacione antes de confiar em Secure Boot.

## Commandas

O Enter não extraía a linha do ring buffer para `linha_cmd`; o parser lia linha vazia/antiga. Corrigido com `read_command` antes de `parse_line`. Buffer 128→512, argumentos 8→16, histórico, Tab, sugestão, permissão e confirmação para destrutivos.

## Panic #UD RIP zero

O stub da IDT lia RIP/ERR/RSP deslocados e trocava RSP/registradores, então a tela podia mostrar RIP zero mesmo com falha real em outro endereço. Corrigido layout uniforme. SSE também não era ativado no boot; agora `cpu_detectar` + `cpu_ativar_recursos` rodam após IDT. Tela preservada, com causa provável, último comando, log e recuperação sem apagar dados.

## Integrações

- Auth única para login gráfico, painel e commandas.
- Primeiro admin sem senha padrão; migração legada com backup e upgrade para PBKDF2 no login certo.
- Auditoria fydb encadeada SHA-256, filtro data/uid/tipo, exportação e viewer admin.
- fydai núcleo/monitor/GUI, matemática Assembly conferida, erro não trava boot.
- Neuralese completa hospedada + subconjunto nativo com memória no fydb.
- BMP/PNG validados com fallback; Multiboot2 framebuffer com limites; YCbCr SSE2 conferido.
- Perfil isolado por uid/fydperm; admin em perfil alheio gera auditoria; bloqueio/troca de sessão.
- Instalador guiado em simulação/imagem; disco real não é apagado em teste.

## Limitações removidas e reais

Removidas: login 20 caracteres, buffer commandas 128, argumentos 8, usuários 256, PBKDF2 10 mil→60 mil no kernel, heap continua limitado, PNG sem decoder, commandas sem histórico/completar.
Reais: kernel fydb registro 512 B, arquivo sistema 512 KiB/slot, PNG 1024×1024, JPEG completo fora do kernel, Neuralese completa hospedada, hardware real/QEMU ainda precisam prova na máquina de Adiel.
