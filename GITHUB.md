# Subir o FydelisTechOS para o GitHub

Um comando, um passo de cada vez:

```bash
./subir-github.sh
```

O script prepara uma cópia limpa em `../fydelistechos-github`, mostra a
lista do que vai subir, procura segredo nos arquivos e só envia depois
das suas duas confirmações. Nada é publicado sem você executar e confirmar.

## O que não sobe

`build/`, discos (`.img`, `.iso`, `.vhd`, `.vdi`, `.vmdk`), backups,
chaves privadas, certificados, `.env`, senhas/tokens e logs. A lista
completa está no `.gitignore` e é a mesma usada na cópia limpa.

ISO e versão VirtualBox vão como arquivo de lançamento (**Releases** do
GitHub), não dentro do código.

## A chave (token) — onde pegar, sem expor

O token **nunca** fica dentro do script, nem na URL, nem no repositório,
e nunca deve ser colado em chat. Duas formas seguras:

1. **GitHub CLI (recomendado):** instale o `gh` e rode `gh auth login`.
   O login abre no navegador, na página oficial do GitHub. Depois disso
   o script detecta e não pede token nenhum.
2. **Token no prompt oculto:** no GitHub logado, foto do perfil →
   **Settings** → **Developer settings** → **Personal access tokens** →
   **Fine-grained tokens** → **Generate new token**. Escolha só o
   repositório do FydelisTechOS, permissão **Contents: Read and write**
   e validade curta (ex.: 30 dias). Copie e cole apenas no prompt oculto
   do script — não aparece na tela e não fica gravado.

Quem usa chave SSH pode informar o endereço `git@github.com:...` e o
script usa a chave local.

## Se o GitHub já tiver trabalho (histórico divergente)

Se o repositório foi criado com README/licença no GitHub, o envio direto
é recusado com `fetch first` — isso **não** é problema de token. O script
agora busca o que está no GitHub e integra com o seu trabalho antes de
enviar, sem apagar nenhum dos dois e nunca com force push. Se houver
conflito no mesmo arquivo, ele para, desfaz a integração e preserva tudo:
me mande a tela que resolvemos arquivo por arquivo.

O usuário do GitHub é o dono do repositório (ex.: `fydelis2025`), não o
e-mail. O script já sugere o usuário certo a partir do endereço; é só
apertar Enter e colar o token no prompt oculto.

## Se o script parar por segredo

Ele mostra só o nome do arquivo, nunca o valor. Tire o segredo do
projeto, **troque a chave** no GitHub/serviço (apagar do arquivo não
basta se já foi compartilhado) e rode de novo.

## Opções úteis

```bash
./subir-github.sh --preparar-apenas   # só prepara e commita local
./subir-github.sh --ajuda             # todas as opções
```
