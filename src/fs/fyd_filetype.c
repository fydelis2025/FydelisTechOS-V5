#include "fs/fyd_filetype.h"

static int fyd_ft_str_iguais_icase(const char *a, const char *b) {
    size_t i = 0;
    if (!a || !b) return 0;
    while (a[i] && b[i]) {
        char ca = a[i];
        char cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + ('a' - 'A'));
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + ('a' - 'A'));
        if (ca != cb) return 0;
        i++;
    }
    return (a[i] == '\0' && b[i] == '\0');
}

static const char *fyd_ft_obter_extensao(const char *caminho) {
    const char *ponto = NULL;
    if (!caminho) return NULL;
    for (size_t i = 0; caminho[i]; i++) {
        if (caminho[i] == '/') {
            ponto = NULL;
        } else if (caminho[i] == '.') {
            ponto = &caminho[i + 1];
        }
    }
    return (ponto && *ponto) ? ponto : NULL;
}

static int fyd_ft_tem_prefixo(const uint8_t *buf, size_t len, const uint8_t *sig, size_t sig_len) {
    if (!buf || !sig || len < sig_len) return 0;
    for (size_t i = 0; i < sig_len; i++) {
        if (buf[i] != sig[i]) return 0;
    }
    return 1;
}

FydFileType fyd_filetype_detectar(const char *caminho, const uint8_t *cabecalho, size_t tam_cabecalho) {
    static const uint8_t sig_elf[4] = { 0x7F, 'E', 'L', 'F' };
    static const uint8_t sig_png[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    static const uint8_t sig_bmp[2] = { 'B', 'M' };
    static const uint8_t sig_ttf[4] = { 0x00, 0x01, 0x00, 0x00 };

    if (fyd_ft_tem_prefixo(cabecalho, tam_cabecalho, sig_elf, sizeof(sig_elf))) {
        return FYD_FTYPE_BINARIO_ELF;
    }
    if (fyd_ft_tem_prefixo(cabecalho, tam_cabecalho, sig_png, sizeof(sig_png))) {
        return FYD_FTYPE_IMAGEM_PNG;
    }
    if (fyd_ft_tem_prefixo(cabecalho, tam_cabecalho, sig_bmp, sizeof(sig_bmp))) {
        return FYD_FTYPE_IMAGEM_BMP;
    }
    if (fyd_ft_tem_prefixo(cabecalho, tam_cabecalho, sig_ttf, sizeof(sig_ttf))) {
        return FYD_FTYPE_FONTE_TTF;
    }

    const char *ext = fyd_ft_obter_extensao(caminho);
    if (!ext) return FYD_FTYPE_DESCONHECIDO;

    if (fyd_ft_str_iguais_icase(ext, "fydcfg"))  return FYD_FTYPE_CONFIG_FYDCFG;
    if (fyd_ft_str_iguais_icase(ext, "fydmenu")) return FYD_FTYPE_MENU_FYDMENU;
    if (fyd_ft_str_iguais_icase(ext, "flog") || fyd_ft_str_iguais_icase(ext, "log")) {
        return FYD_FTYPE_LOG_FYDLOG;
    }
    if (fyd_ft_str_iguais_icase(ext, "txt") || fyd_ft_str_iguais_icase(ext, "md") ||
        fyd_ft_str_iguais_icase(ext, "c")   || fyd_ft_str_iguais_icase(ext, "h") ||
        fyd_ft_str_iguais_icase(ext, "asm") || fyd_ft_str_iguais_icase(ext, "cfg")) {
        return FYD_FTYPE_TEXTO;
    }
    if (fyd_ft_str_iguais_icase(ext, "png")) return FYD_FTYPE_IMAGEM_PNG;
    if (fyd_ft_str_iguais_icase(ext, "bmp")) return FYD_FTYPE_IMAGEM_BMP;
    if (fyd_ft_str_iguais_icase(ext, "ttf")) return FYD_FTYPE_FONTE_TTF;
    if (fyd_ft_str_iguais_icase(ext, "svg")) return FYD_FTYPE_VETOR_SVG;
    if (fyd_ft_str_iguais_icase(ext, "elf") || fyd_ft_str_iguais_icase(ext, "bin")) {
        return FYD_FTYPE_BINARIO_ELF;
    }

    return FYD_FTYPE_DESCONHECIDO;
}

const char *fyd_filetype_nome(FydFileType tipo) {
    switch (tipo) {
        case FYD_FTYPE_TEXTO:         return "Texto / Codigo";
        case FYD_FTYPE_CONFIG_FYDCFG: return "Configuracao FYDCFG";
        case FYD_FTYPE_MENU_FYDMENU:  return "Menu FYDMENU";
        case FYD_FTYPE_LOG_FYDLOG:    return "Log do Sistema";
        case FYD_FTYPE_BINARIO_ELF:   return "Binario ELF";
        case FYD_FTYPE_IMAGEM_PNG:    return "Imagem PNG";
        case FYD_FTYPE_IMAGEM_BMP:    return "Imagem BMP";
        case FYD_FTYPE_FONTE_TTF:     return "Fonte TrueType";
        case FYD_FTYPE_VETOR_SVG:     return "Vetor SVG";
        case FYD_FTYPE_DESCONHECIDO:
        default:                      return "Desconhecido";
    }
}

const char *fyd_filetype_extensao_padrao(FydFileType tipo) {
    switch (tipo) {
        case FYD_FTYPE_TEXTO:         return "txt";
        case FYD_FTYPE_CONFIG_FYDCFG: return "fydcfg";
        case FYD_FTYPE_MENU_FYDMENU:  return "fydmenu";
        case FYD_FTYPE_LOG_FYDLOG:    return "flog";
        case FYD_FTYPE_BINARIO_ELF:   return "elf";
        case FYD_FTYPE_IMAGEM_PNG:    return "png";
        case FYD_FTYPE_IMAGEM_BMP:    return "bmp";
        case FYD_FTYPE_FONTE_TTF:     return "ttf";
        case FYD_FTYPE_VETOR_SVG:     return "svg";
        case FYD_FTYPE_DESCONHECIDO:
        default:                      return "bin";
    }
}
