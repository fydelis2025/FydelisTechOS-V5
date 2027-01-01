#include "neuralese.h"
#include <stdio.h>
#include <string.h>

size_t nrl_json_escape(const char *src, char *dst, size_t dst_max) {
    if (!dst || dst_max == 0) return 0;
    if (!src) {
        dst[0] = '\0';
        return 0;
    }
    size_t j = 0;
    for (size_t i = 0; src[i] != '\0'; i++) {
        unsigned char c = (unsigned char)src[i];
        char esc_char = 0;
        switch (c) {
            case '"':  esc_char = '"';  break;
            case '\\': esc_char = '\\'; break;
            case '\b': esc_char = 'b';  break;
            case '\f': esc_char = 'f';  break;
            case '\n': esc_char = 'n';  break;
            case '\r': esc_char = 'r';  break;
            case '\t': esc_char = 't';  break;
            default: break;
        }
        if (esc_char != 0) {
            if (j + 2 >= dst_max) break;
            dst[j++] = '\\';
            dst[j++] = esc_char;
        } else if (c >= 0x20) {
            if (j + 1 >= dst_max) break;
            dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
    return j;
}

bool nrl_extract_json_field(const char *raw_json, size_t len, const char *field, char *out, size_t max) {
    if (!raw_json || !field || !out || max == 0) return false;
    FjParse jp;
    fjparse_inicializar(&jp, raw_json, len);
    if (!fjparse_executar(&jp)) return false;

    const char *val = fjparse_buscar_string(&jp, field);
    if (val) {
        snprintf(out, max, "%s", val);
        return true;
    }

    size_t sub_len = 0;
    const char *sub = fjparse_localizar_subobjeto(&jp, "message", &sub_len);
    if (sub && sub_len > 0) {
        FjParse sub_jp;
        fjparse_inicializar(&sub_jp, sub, sub_len);
        if (fjparse_executar(&sub_jp)) {
            const char *c = fjparse_buscar_string(&sub_jp, "content");
            if (c) {
                snprintf(out, max, "%s", c);
                return true;
            }
        }
    }
    return false;
}
