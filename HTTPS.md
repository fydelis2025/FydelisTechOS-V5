# HTTPS/TLS no Fydelis-Web — módulo criado

Autor: Adiel Santos Fontes (fyd_). Gemini — mentor. Muse — coautor/bancada.

O módulo que faltava agora existe: `src/core/net/fyd_tls.c` (API em
`include/core/fyd_tls.h`), ligado ao Fydelis-Web pelo mesmo caminho do
HTTP (`src/core/net/http.c`). Nada de fingir conexão segura: se o
certificado não conferir, a página **não abre** e o erro diz a etapa.

## Como usar (live)

1. Abra o **Fydelis-Web**.
2. Digite `fydelistechos.com.br` e aperte **ENTER**.
   Nome de site sem `http://` abre em **HTTPS** automaticamente
   (DNS → TCP 443 → TLS 1.3 → redirecionamento → conteúdo principal).
3. O favorito **[fydelistechos.com.br]** faz o mesmo com um clique,
   sem esconder o caminho de digitar ao vivo.
4. Endereço local do firewall: digite só o IP (ex.: o endereço da sua
   rede local). IP sem esquema abre em **HTTP**, que é como painel
   local normalmente responde. Se o painel exigir HTTPS, digite
   `https://` + IP explicitamente.
5. Se algo falhar, a tela mostra a etapa: `DNS:`, `TCP:`, `TLS:` ou
   `HTTP:` com o motivo em português. No terminal, o comando
   `internet` mostra link, DHCP (IP/gateway/DNS), ARP do gateway e o
   teste DNS+HTTP, etapa por etapa.

## O que o TLS faz de verdade

- **TLS 1.3** real: ClientHello com SNI, ALPN `http/1.1`, HelloRetryRequest,
  handshake cifrado, Finished dos dois lados, dados de aplicação,
  alertas e `close_notify`.
- Suíte única e moderna: `TLS_AES_128_GCM_SHA256` + **X25519**.
- Assinaturas aceitas: ECDSA P-256/P-384 e RSA-PSS SHA-256/SHA-384
  (CertificateVerify); cadeia com SHA-256/SHA-384 (RSA ou ECDSA).
- **Validação de certificado completa**: cadeia até uma raiz confiável,
  nome do site no SAN (ou IP no SAN), validade (relógio RTC como UTC),
  BasicConstraints de CA e EKU `serverAuth`. Nome errado, certificado
  vencido ou raiz desconhecida = erro claro, sem entregar a página.
- **Raízes embutidas**: 22 raízes públicas comuns (Let's Encrypt ISRG
  X1/X2, Google GTS, DigiCert, Sectigo, GlobalSign, USERTrust, Amazon,
  Microsoft, Starfield, IdenTrust) em `src/core/net/fyd_raizes.h`.
- **Raiz do dono**: para servidor local com CA própria (ex.: painel do
  Guard com certificado interno), coloque o certificado da CA em
  formato DER em `/fyd/seguranca/raiz.der`. É uma decisão explícita de
  confiança do dono — sem esse arquivo, CA desconhecida é recusada.
- Aleatoriedade: RDRAND quando a CPU oferece; sem RDRAND, mistura de
  TSC/ticks (mais fraca, registrada no código).

## Limites honestos

- Sem OCSP/CRL (revogação) e sem Certificate Transparency ainda.
- Só TLS 1.3 com a suíte acima: servidor que só fala TLS 1.2 ou só
  ChaCha20/AES-256 recebe erro claro, não conexão falsa.
- `KeyUpdate` do servidor encerra com erro claro (raro em site comum).
- O relógio é lido do RTC como UTC: se o relógio da máquina estiver
  muito errado, certificado válido pode parecer vencido — a mensagem
  diz isso.
- A prova pública depende da rede: na VM de desenvolvimento o DNS
  público não respondeu (rede isolada), então a prova foi contra
  servidor TLS local de teste (certificado ECDSA + CA do dono) e o
  caminho de digitar o site foi provado até o erro por etapa sem
  travar. Na sua rede cabeada, o mesmo caminho abre o site.

## Provas

- Hospedado: vetores SHA-384/HKDF/AES-GCM/X25519/RSA-PSS e handshake
  completo contra servidor TLS 1.3 local (folha RSA e ECDSA), com
  negativos: CA desconhecida e nome errado recusados.
- QEMU (`tests/test_https_qemu.py`): DHCP real na VM, HTTPS local com
  código 200 no log serial (`WEB OK ... codigo=200`), digitar
  `fydelistechos.com.br` abre ou mostra erro por etapa sem travar.
