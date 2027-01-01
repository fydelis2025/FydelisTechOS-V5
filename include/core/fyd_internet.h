/* Internet de verdade do FydelisTechOS (fyd_): ARP + IPv4 + DNS + TCP/HTTP
   sobre a rede cabeada e1000. Sem inventar: estado so muda com pacote real.
   Autor: Adiel Santos Fontes. */
#ifndef FYD_INTERNET_H
#define FYD_INTERNET_H
#include <stdint.h>
#include <stddef.h>

void fyd_internet_tick(void);          /* bombeia RX, DHCP, DNS, HTTP, teste */
void fyd_internet_testar(void);        /* DNS + HTTP em example.com */
const char *fyd_internet_estado(void); /* texto p/ bot/monitor/browser */
int fyd_internet_ok(void);             /* 1 so apos DNS+HTTP provados */

/* Envia IPv4 resolvendo MAC por ARP (gateway fora da sub-rede).
   0 ok, -1 sem rede, -2 ARP pendente (tente de novo no tick). */
int fyd_ip_enviar(uint32_t ip_destino_host, uint8_t protocolo,
                  const uint8_t *payload, int len);

/* DNS assincrono (um por vez): iniciar, depois consultar no tick. */
int fyd_dns_iniciar(const char *nome); /* 0 ok, -1 sem DNS/ocupado */
int fyd_dns_estado(uint32_t *ip_host); /* 0 pronto, 1 esperando, -1 erro */
const char *fyd_dns_erro(void);

uint32_t fyd_ip_gateway_host(void);
uint32_t fyd_ip_dns_host(void);
uint32_t fyd_ip_local_host(void);

void fyd_rede_diagnostico(char *saida, size_t tam);
#endif