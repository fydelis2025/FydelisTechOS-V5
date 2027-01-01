#ifndef FYDELIS_FS_FYD_FILETYPE_H
#define FYDELIS_FS_FYD_FILETYPE_H

#include <stdint.h>
#include <stddef.h>

typedef enum {
    FYD_FTYPE_DESCONHECIDO = 0,
    FYD_FTYPE_TEXTO,
    FYD_FTYPE_CONFIG_FYDCFG,
    FYD_FTYPE_MENU_FYDMENU,
    FYD_FTYPE_LOG_FYDLOG,
    FYD_FTYPE_BINARIO_ELF,
    FYD_FTYPE_IMAGEM_PNG,
    FYD_FTYPE_IMAGEM_BMP,
    FYD_FTYPE_FONTE_TTF,
    FYD_FTYPE_VETOR_SVG
} FydFileType;

FydFileType fyd_filetype_detectar(const char *caminho, const uint8_t *cabecalho, size_t tam_cabecalho);
const char *fyd_filetype_nome(FydFileType tipo);
const char *fyd_filetype_extensao_padrao(FydFileType tipo);

#endif /* FYDELIS_FS_FYD_FILETYPE_H */
