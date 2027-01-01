#ifndef FYD_ISO_H
#define FYD_ISO_H
#include <stdint.h>
/* Leitor ATAPI/ISO9660 (fyd_): acha /BOOT/BOOT.IMG na ISO de boot
   para o instalador copiar o sistema para o disco alvo.
   Autor: Adiel Santos Fontes. */
int fyd_iso_origem_presente(void);          /* 1 se achou BOOT.IMG */
uint64_t fyd_iso_origem_setores(void);      /* setores de 512 da imagem */
int fyd_iso_ler_setor512(uint64_t lba, void *buf); /* 1 ok, 0 erro */
#endif
