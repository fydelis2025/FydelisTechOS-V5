#include "neuralese.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

void nrl_vec_embed_text(const char *text, NrlVec *out) {
    if (!out) return;
    memset(out->data, 0, sizeof(out->data));
    out->dim = NRL_VEC_DIM;
    snprintf(out->source_text, sizeof(out->source_text), "%s", text ? text : "");

    if (!text || !text[0]) return;

    uint32_t h1 = 2166136261u;
    size_t len = strlen(text);
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)text[i];
        h1 ^= c;
        h1 *= 16777619u;
        out->data[i % NRL_VEC_DIM] += ((double)(c % 31) + 1.0) / 32.0;
    }

    double norm = 0.0;
    for (int i = 0; i < NRL_VEC_DIM; i++) {
        out->data[i] += (double)((h1 >> (i * 3)) & 0x7) * 0.05;
        norm += out->data[i] * out->data[i];
    }
    norm = sqrt(norm);
    if (norm > 1e-9) {
        for (int i = 0; i < NRL_VEC_DIM; i++) {
            out->data[i] /= norm;
        }
    }
}

void nrl_vec_scale(const NrlVec *a, double s, NrlVec *out) {
    out->dim = a->dim;
    snprintf(out->source_text, sizeof(out->source_text), "%s", a->source_text);
    for (int i = 0; i < a->dim; i++) {
        out->data[i] = a->data[i] * s;
    }
}

void nrl_vec_add(const NrlVec *a, const NrlVec *b, NrlVec *out) {
    int d = a->dim < b->dim ? a->dim : b->dim;
    out->dim = d;
    snprintf(out->source_text, sizeof(out->source_text), "%s", a->source_text);
    for (int i = 0; i < d; i++) {
        out->data[i] = a->data[i] + b->data[i];
    }
}

void nrl_vec_sub(const NrlVec *a, const NrlVec *b, NrlVec *out) {
    int d = a->dim < b->dim ? a->dim : b->dim;
    out->dim = d;
    snprintf(out->source_text, sizeof(out->source_text), "%s", a->source_text);
    for (int i = 0; i < d; i++) {
        out->data[i] = a->data[i] - b->data[i];
    }
}

void nrl_vec_hadamard(const NrlVec *a, const NrlVec *b, NrlVec *out) {
    int d = a->dim < b->dim ? a->dim : b->dim;
    out->dim = d;
    snprintf(out->source_text, sizeof(out->source_text), "%s", a->source_text);
    for (int i = 0; i < d; i++) {
        out->data[i] = a->data[i] * b->data[i];
    }
}

double nrl_vec_cosine_sim(const NrlVec *a, const NrlVec *b) {
    int d = a->dim < b->dim ? a->dim : b->dim;
    double dot = 0.0, na = 0.0, nb = 0.0;
    for (int i = 0; i < d; i++) {
        dot += a->data[i] * b->data[i];
        na  += a->data[i] * a->data[i];
        nb  += b->data[i] * b->data[i];
    }
    double denom = sqrt(na) * sqrt(nb);
    if (denom < 1e-9) return 0.0;
    return dot / denom;
}

void nrl_vec_format(const NrlVec *v, char *buf, size_t max) {
    size_t pos = 0;
    pos += (size_t)snprintf(buf + pos, max - pos, "[");
    for (int i = 0; i < v->dim && pos + 16 < max; i++) {
        pos += (size_t)snprintf(buf + pos, max - pos, "%.3f%s",
            v->data[i], (i + 1 < v->dim) ? ", " : "");
    }
    snprintf(buf + pos, max - pos, "]");
}

void nrl_wire_encode_frame(const NrlWire *wire, const NrlVec *sig, const NrlVec *w, NrlFrame *out) {
    out->mode = wire->mode;
    out->signal_vec = *sig;
    out->weight_vec = *w;
    snprintf(out->wire_name, sizeof(out->wire_name), "%s", wire->name);

    char w_hex[64] = {0};
    char v_hex[64] = {0};
    size_t wp = 0, vp = 0;

    for (int i = 0; i < NRL_VEC_DIM; i++) {
        int wi = (int)(w->data[i] * 255.0);
        if (wi < 0) wi = 0;
        if (wi > 255) wi = 255;
        wp += (size_t)snprintf(w_hex + wp, sizeof(w_hex) - wp, "%02X", (unsigned)wi);

        int vi = (int)((sig->data[i] + 1.0) * 127.5);
        if (vi < 0) vi = 0;
        if (vi > 255) vi = 255;
        vp += (size_t)snprintf(v_hex + vp, sizeof(v_hex) - vp, "%02X", (unsigned)vi);
    }

    snprintf(out->encoded_code, sizeof(out->encoded_code),
        "%s|M:%02X|D:%d|W:%s|V:%s|INTENT:%.380s",
        wire->protocol, wire->mode, NRL_VEC_DIM, w_hex, v_hex, sig->source_text);
}

static bool fyd_hex_valido(const char *fyd_txt, int fyd_qtd) {
    for (int fyd_i = 0; fyd_i < fyd_qtd; fyd_i++) {
        char fyd_c = fyd_txt[fyd_i];
        bool fyd_ok = (fyd_c >= '0' && fyd_c <= '9') ||
                      (fyd_c >= 'A' && fyd_c <= 'F') ||
                      (fyd_c >= 'a' && fyd_c <= 'f');
        if (!fyd_ok) return false;
    }
    return true;
}

bool nrl_wire_decode_frame(const char *wire_code, NrlFrame *out) {
    if (!wire_code || !out) return false;
    if (strncmp(wire_code, "NRL1|M:", 7) != 0) return false;
    if (!fyd_hex_valido(wire_code + 7, 2)) return false;
    unsigned int fyd_modo = 0;
    if (sscanf(wire_code + 7, "%02X", &fyd_modo) != 1 || fyd_modo < 1 || fyd_modo > 4) return false;
    char fyd_dim_esperada[16];
    snprintf(fyd_dim_esperada, sizeof(fyd_dim_esperada), "|D:%d|W:", NRL_VEC_DIM);
    const char *fyd_w = strstr(wire_code, fyd_dim_esperada);
    if (!fyd_w) return false;
    fyd_w += strlen(fyd_dim_esperada);
    if (!fyd_hex_valido(fyd_w, NRL_VEC_DIM * 2)) return false;
    const char *v_tag = strstr(fyd_w, "|V:");
    if (!v_tag || v_tag != fyd_w + (NRL_VEC_DIM * 2)) return false;
    v_tag += 3;
    if (!fyd_hex_valido(v_tag, NRL_VEC_DIM * 2)) return false;
    if (strncmp(v_tag + (NRL_VEC_DIM * 2), "|INTENT:", 8) != 0) return false;

    out->mode = (uint8_t)fyd_modo;
    out->signal_vec.dim = NRL_VEC_DIM;
    out->weight_vec.dim = NRL_VEC_DIM;
    for (int i = 0; i < NRL_VEC_DIM; i++) {
        unsigned int byte_val = 0, fyd_peso = 0;
        if (sscanf(v_tag + (i * 2), "%02X", &byte_val) != 1) return false;
        if (sscanf(fyd_w + (i * 2), "%02X", &fyd_peso) != 1) return false;
        out->signal_vec.data[i] = ((double)byte_val / 127.5) - 1.0;
        out->weight_vec.data[i] = (double)fyd_peso / 255.0;
    }
    return true;
}
